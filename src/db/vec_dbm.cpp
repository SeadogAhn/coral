/*!
    \file       vec_dbm.cpp
    \brief      Actian Vector / Ingres IIAPI database manager implementation (VLA-free & RAII safe)
    \author     seadog.ahn@gmail.com
    \date       2007-2026
*/

#include "vec_dbm.h"

#if CORAL_HAS_VECTORDB

#include "log_manager.h"
#include "scope_guard.h"
#include "utility.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <vector>

namespace coral {

vec_dbm::vec_dbm(const std::string& db, const std::string& user, const std::string& password)
    : db_(db), user_(user), password_(password) {
    init();
    connect(db_, user_, password_);
}

vec_dbm::~vec_dbm() {
    try { disconn(); } catch (...) {}
    try { terminate(); } catch (...) {}
}

void vec_dbm::select(const std::string& query_str, std::ostream& os) {
    exec_statement(query_str);
    CORAL_DEFER(try { close(); } catch (...) {});
    get_descriptor(os);
    get_columns(os);
}

void vec_dbm::select(const std::string& query_str, db_data_set_t& db_data_set) {
    db_data_set.clear();
    exec_statement(query_str);
    CORAL_DEFER(try { close(); } catch (...) {});
    get_descriptor(db_data_set.col_names);
    get_columns(db_data_set.data_container);
}

void vec_dbm::query(const std::string& query_str) {
    exec_statement(query_str);
    CORAL_DEFER(try { close(); } catch (...) {});
    query_info();
}

void vec_dbm::insert(const std::string& query_str, db_data_set_t& /*db_data_set*/) {
    query(query_str);
}

void vec_dbm::exec_statement(const std::string& query_str) {
    query_parm_.qy_genParm.gp_callback = nullptr;
    query_parm_.qy_genParm.gp_closure  = nullptr;
    query_parm_.qy_connHandle          = conn_handle_;
    query_parm_.qy_queryType           = IIAPI_QT_QUERY;
    query_parm_.qy_queryText           = const_cast<II_CHAR*>(query_str.c_str());
    query_parm_.qy_flags               = 0;
    query_parm_.qy_parameters          = FALSE;
    query_parm_.qy_tranHandle          = tran_handle_;
    query_parm_.qy_stmtHandle          = nullptr;

    IIapi_query(&query_parm_);
    wait(query_parm_.qy_genParm);
    check_error(query_parm_.qy_genParm);
    tran_handle_ = query_parm_.qy_tranHandle;
    stmt_handle_ = query_parm_.qy_stmtHandle;
}

void vec_dbm::query_info() {
    get_qinfo_parm_.gq_genParm.gp_callback = nullptr;
    get_qinfo_parm_.gq_genParm.gp_closure  = nullptr;
    get_qinfo_parm_.gq_stmtHandle          = stmt_handle_;
    IIapi_getQueryInfo(&get_qinfo_parm_);
    wait(get_qinfo_parm_.gq_genParm);
    check_qinfo();
    check_error(get_qinfo_parm_.gq_genParm);
}

void vec_dbm::get_descriptor(std::ostream& os) {
    get_descr_parm_.gd_genParm.gp_callback = nullptr;
    get_descr_parm_.gd_genParm.gp_closure  = nullptr;
    get_descr_parm_.gd_stmtHandle          = stmt_handle_;
    get_descr_parm_.gd_descriptorCount     = 0;
    get_descr_parm_.gd_descriptor          = nullptr;

    IIapi_getDescriptor(&get_descr_parm_);
    wait(get_descr_parm_.gd_genParm);
    check_error(get_descr_parm_.gd_genParm);

    for (long i = 0; i < get_descr_parm_.gd_descriptorCount; ++i) {
        if (i > 0) os << ',';
        os << get_descr_parm_.gd_descriptor[i].ds_columnName;
    }
    os << '\n';
}

void vec_dbm::get_descriptor(db_data_set_t::col_field_t& col_names) {
    get_descr_parm_.gd_genParm.gp_callback = nullptr;
    get_descr_parm_.gd_genParm.gp_closure  = nullptr;
    get_descr_parm_.gd_stmtHandle          = stmt_handle_;
    get_descr_parm_.gd_descriptorCount     = 0;
    get_descr_parm_.gd_descriptor          = nullptr;

    IIapi_getDescriptor(&get_descr_parm_);
    wait(get_descr_parm_.gd_genParm);
    check_error(get_descr_parm_.gd_genParm);

    const auto count = static_cast<size_t>(get_descr_parm_.gd_descriptorCount);
    col_names.resize(count);
    for (size_t i = 0; i < count; ++i) {
        col_names[i] = get_descr_parm_.gd_descriptor[i].ds_columnName;
    }
}

void vec_dbm::get_columns(std::ostream& os) {
    const auto col_count = static_cast<size_t>(get_descr_parm_.gd_descriptorCount);
    std::vector<std::vector<char>> col_storage(col_count);
    std::vector<IIAPI_DATAVALUE> data_buffer(col_count);

    get_col_parm_.gc_genParm.gp_callback = nullptr;
    get_col_parm_.gc_genParm.gp_closure  = nullptr;
    get_col_parm_.gc_rowCount            = 1;
    get_col_parm_.gc_columnCount         = get_descr_parm_.gd_descriptorCount;
    get_col_parm_.gc_rowsReturned        = 0;
    get_col_parm_.gc_stmtHandle          = stmt_handle_;
    get_col_parm_.gc_moreSegments        = 0;
    get_col_parm_.gc_columnData          = data_buffer.data();

    for (size_t i = 0; i < col_count; ++i) {
        col_storage[i].resize(std::max<size_t>(1u, static_cast<size_t>(get_descr_parm_.gd_descriptor[i].ds_length)));
        data_buffer[i].dv_value = col_storage[i].data();
    }

    size_t row_cnt = 0;
    constexpr size_t flush_rows = 10000;
    std::ostringstream oss;

    while (true) {
        IIapi_getColumns(&get_col_parm_);
        wait(get_col_parm_.gc_genParm);
        if (get_col_parm_.gc_genParm.gp_status >= IIAPI_ST_NO_DATA) break;

        for (size_t i = 0; i < col_count; ++i) {
            if (i > 0) oss << ',';
            if (!get_col_parm_.gc_columnData[i].dv_null) {
                oss << convert_data_to_string(get_descr_parm_.gd_descriptor[i],
                                              get_col_parm_.gc_columnData[i]);
            }
        }
        oss << '\n';
        if (++row_cnt % flush_rows == 0) {
            os << oss.str();
            oss.str(std::string());
        }
    }
    os << oss.str();
}

void vec_dbm::get_columns(db_data_set_t::data_container_t& data_container) {
    const auto col_count = static_cast<size_t>(get_descr_parm_.gd_descriptorCount);
    std::vector<std::vector<char>> col_storage(col_count);
    std::vector<IIAPI_DATAVALUE> data_buffer(col_count);

    get_col_parm_.gc_genParm.gp_callback = nullptr;
    get_col_parm_.gc_genParm.gp_closure  = nullptr;
    get_col_parm_.gc_rowCount            = 1;
    get_col_parm_.gc_columnCount         = get_descr_parm_.gd_descriptorCount;
    get_col_parm_.gc_rowsReturned        = 0;
    get_col_parm_.gc_stmtHandle          = stmt_handle_;
    get_col_parm_.gc_moreSegments        = 0;
    get_col_parm_.gc_columnData          = data_buffer.data();

    for (size_t i = 0; i < col_count; ++i) {
        col_storage[i].resize(std::max<size_t>(1u, static_cast<size_t>(get_descr_parm_.gd_descriptor[i].ds_length)));
        data_buffer[i].dv_value = col_storage[i].data();
    }

    while (true) {
        IIapi_getColumns(&get_col_parm_);
        wait(get_col_parm_.gc_genParm);
        if (get_col_parm_.gc_genParm.gp_status >= IIAPI_ST_NO_DATA) break;

        db_data_set_t::row_record_t row(col_count);
        for (size_t i = 0; i < col_count; ++i) {
            if (!get_col_parm_.gc_columnData[i].dv_null) {
                row[i] = convert_data_to_string(get_descr_parm_.gd_descriptor[i],
                                                get_col_parm_.gc_columnData[i]);
            }
        }
        data_container.push_back(std::move(row));
    }
}

std::string vec_dbm::convert_data_to_string(IIAPI_DESCRIPTOR& desc, IIAPI_DATAVALUE& col_data) noexcept {
    std::string val;
    switch (desc.ds_dataType) {
    case IIAPI_BYTE_TYPE:
    case IIAPI_CHA_TYPE:
    case IIAPI_CHR_TYPE:
    case IIAPI_LBYTE_TYPE:
    case IIAPI_LVCH_TYPE:
    case IIAPI_LTXT_TYPE:
    case IIAPI_LOGKEY_TYPE:
    case IIAPI_TXT_TYPE:
        val.assign(static_cast<const char*>(col_data.dv_value), col_data.dv_length);
        break;
    case IIAPI_VBYTE_TYPE:
    case IIAPI_VCH_TYPE:
        if (col_data.dv_length >= 2) {
            uint16_t vch_len = 0;
            std::memcpy(&vch_len, col_data.dv_value, sizeof(vch_len));
            const size_t max_avail = static_cast<size_t>(col_data.dv_length) - 2u;
            val.assign(static_cast<const char*>(col_data.dv_value) + 2,
                       std::min<size_t>(vch_len, max_avail));
        }
        break;
    case IIAPI_FLT_TYPE:
        if (desc.ds_length == 4) {
            float f = 0.0f;
            std::memcpy(&f, col_data.dv_value, 4);
            val = std::to_string(f);
        } else if (desc.ds_length == 8) {
            double d = 0.0;
            std::memcpy(&d, col_data.dv_value, 8);
            val = std::to_string(d);
        }
        break;
    case IIAPI_BOOL_TYPE: {
        uint8_t b = 0;
        if (desc.ds_length >= 1) {
            std::memcpy(&b, col_data.dv_value, 1);
        }
        val = (b != 0) ? "1" : "0";
        break;
    }
    case IIAPI_INT_TYPE: {
        if (desc.ds_length == 1) {
            int8_t v = 0;
            std::memcpy(&v, col_data.dv_value, 1);
            val = std::to_string(static_cast<int>(v));
        } else if (desc.ds_length == 2) {
            int16_t v = 0;
            std::memcpy(&v, col_data.dv_value, 2);
            val = std::to_string(v);
        } else if (desc.ds_length == 4) {
            int32_t v = 0;
            std::memcpy(&v, col_data.dv_value, 4);
            val = std::to_string(v);
        } else if (desc.ds_length >= 8) {
            int64_t v = 0;
            std::memcpy(&v, col_data.dv_value, 8);
            val = std::to_string(v);
        }
        break;
    }
    case IIAPI_DTE_TYPE:
    case IIAPI_DATE_TYPE:
    case IIAPI_TIME_TYPE:
    case IIAPI_TS_TYPE:
        val = convert_date_time_to_string(desc, col_data.dv_value);
        break;
    default:
        break;
    }
    return val;
}

std::string vec_dbm::convert_date_time_to_string(IIAPI_DESCRIPTOR& desc, II_PTR value_ptr) noexcept {
    std::string str_val(32, '\0');
    IIAPI_SETENVPRMPARM set_env{};
    II_LONG fmt = IIAPI_EPV_DFRMT_YMD;
    set_env.se_envHandle = env_handle_;
    set_env.se_paramID = IIAPI_EP_DATE_FORMAT;
    set_env.se_paramValue = reinterpret_cast<II_PTR>(&fmt);
    IIapi_setEnvParam(&set_env);

    IIAPI_CONVERTPARM conv{};
    conv.cv_srcDesc = desc;
    conv.cv_srcDesc.ds_nullable = FALSE;
    conv.cv_srcValue.dv_null = FALSE;
    conv.cv_srcValue.dv_length = desc.ds_length;
    conv.cv_srcValue.dv_value = value_ptr;

    conv.cv_dstDesc.ds_dataType = IIAPI_CHA_TYPE;
    conv.cv_dstDesc.ds_nullable = FALSE;
    conv.cv_dstDesc.ds_length = static_cast<II_INT2>(str_val.size());
    conv.cv_dstValue.dv_null = FALSE;
    conv.cv_dstValue.dv_length = static_cast<II_UINT2>(str_val.size());
    conv.cv_dstValue.dv_value = &str_val[0];

    IIapi_convertData(&conv);
    const size_t converted_len = std::min<size_t>(conv.cv_dstValue.dv_length, str_val.size());
    str_val.resize(converted_len);
    const size_t nul_pos = str_val.find('\0');
    if (nul_pos != std::string::npos) {
        str_val.resize(nul_pos);
    }
    while (!str_val.empty() && str_val.back() == ' ') {
        str_val.pop_back();
    }
    return str_val;
}

void vec_dbm::init() {
    IIAPI_INITPARM init_parm{};
    init_parm.in_version = IIAPI_VERSION_7;
    init_parm.in_timeout = -1;
    IIapi_initialize(&init_parm);
    env_handle_ = init_parm.in_envHandle;
}

void vec_dbm::terminate() {
    if (!env_handle_) return;
    IIAPI_RELENVPARM rel_parm{};
    IIAPI_TERMPARM term_parm{};
    rel_parm.re_envHandle = env_handle_;
    IIapi_releaseEnv(&rel_parm);
    IIapi_terminate(&term_parm);
    env_handle_ = nullptr;
}

IIAPI_STATUS vec_dbm::connect(const std::string& db_name,
                              const std::string& user,
                              const std::string& pass) {
    if (!db_name.empty()) db_ = db_name;
    if (!user.empty())    user_ = user;
    if (!pass.empty())    password_ = pass;

    IIAPI_CONNPARM conn_parm{};
    conn_parm.co_type = IIAPI_CT_SQL;
    conn_parm.co_target = const_cast<II_CHAR*>(db_.c_str());
    conn_parm.co_connHandle = env_handle_;
    conn_parm.co_username = const_cast<II_CHAR*>(user_.c_str());
    conn_parm.co_password = const_cast<II_CHAR*>(password_.c_str());
    conn_parm.co_timeout = -1;

    IIapi_connect(&conn_parm);
    wait(conn_parm.co_genParm);
    try {
        check_error(conn_parm.co_genParm);
    } catch (...) {
        if (conn_parm.co_connHandle) {
            conn_handle_ = conn_parm.co_connHandle;
            abort();
        }
        throw;
    }
    conn_handle_ = conn_parm.co_connHandle;
    return conn_parm.co_genParm.gp_status;
}

IIAPI_STATUS vec_dbm::disconn() {
    if (!conn_handle_) return IIAPI_ST_SUCCESS;
    IIAPI_DISCONNPARM disconn_parm{};
    disconn_parm.dc_connHandle = conn_handle_;
    IIapi_disconnect(&disconn_parm);
    wait(disconn_parm.dc_genParm);
    check_error(disconn_parm.dc_genParm);
    conn_handle_ = nullptr;
    return disconn_parm.dc_genParm.gp_status;
}

void vec_dbm::cancel() {
    IIAPI_CANCELPARM cancel_parm{};
    cancel_parm.cn_stmtHandle = stmt_handle_;
    IIapi_cancel(&cancel_parm);
    wait(cancel_parm.cn_genParm);
    check_error(cancel_parm.cn_genParm);
}

void vec_dbm::rollback() {
    IIAPI_ROLLBACKPARM rb{};
    rb.rb_tranHandle = tran_handle_;
    IIapi_rollback(&rb);
    wait(rb.rb_genParm);
    check_error(rb.rb_genParm);
    tran_handle_ = nullptr;
}

void vec_dbm::commit() {
    IIAPI_COMMITPARM cm{};
    cm.cm_tranHandle = tran_handle_;
    IIapi_commit(&cm);
    wait(cm.cm_genParm);
    check_error(cm.cm_genParm);
    tran_handle_ = nullptr;
}

void vec_dbm::autocommit_on() {
    IIAPI_AUTOPARM ap{};
    ap.ac_connHandle = conn_handle_;
    IIapi_autocommit(&ap);
    wait(ap.ac_genParm);
    check_error(ap.ac_genParm);
    tran_handle_ = ap.ac_tranHandle;
}

void vec_dbm::autocommit_off() {
    IIAPI_AUTOPARM ap{};
    ap.ac_tranHandle = tran_handle_;
    IIapi_autocommit(&ap);
    wait(ap.ac_genParm);
    check_error(ap.ac_genParm);
}

void vec_dbm::abort() {
    if (!conn_handle_) return;
    IIAPI_ABORTPARM ab{};
    ab.ab_connHandle = conn_handle_;
    IIapi_abort(&ab);
    wait(ab.ab_genParm);
    conn_handle_ = nullptr;
}

void vec_dbm::close() {
    if (!stmt_handle_) return;
    IIAPI_CLOSEPARM cl{};
    cl.cl_stmtHandle = stmt_handle_;
    IIapi_close(&cl);
    wait(cl.cl_genParm);
    check_error(cl.cl_genParm);
    stmt_handle_ = nullptr;
}

void vec_dbm::check_error(IIAPI_GENPARM& gen_parm) {
    if (gen_parm.gp_status == IIAPI_ST_SUCCESS) return;
    std::ostringstream oss;
    oss << "VectorDB IIAPI status=" << gen_parm.gp_status;
    if (gen_parm.gp_errorHandle) {
        IIAPI_GETEINFOPARM err{};
        err.ge_errorHandle = gen_parm.gp_errorHandle;
        while (true) {
            IIapi_getErrorInfo(&err);
            if (err.ge_status != IIAPI_ST_SUCCESS) break;
            oss << " [" << (err.ge_message ? err.ge_message : "") << "]";
        }
    }
    throw database_error(oss.str());
}

void vec_dbm::check_qinfo() {
    if (get_qinfo_parm_.gq_mask & IIAPI_GQ_ROW_COUNT) {
        log_manager::write(app_name(),
                           format_string("VectorDB row count = %d", get_qinfo_parm_.gq_rowCount));
    }
}

void vec_dbm::wait(IIAPI_GENPARM& gen_parm) {
    IIAPI_WAITPARM wait_parm{};
    while (gen_parm.gp_completed == FALSE) {
        wait_parm.wt_timeout = -1;
        IIapi_wait(&wait_parm);
        if (wait_parm.wt_status != IIAPI_ST_SUCCESS) {
            gen_parm.gp_status = wait_parm.wt_status;
            break;
        }
    }
}

} // namespace coral

#endif // CORAL_HAS_VECTORDB
