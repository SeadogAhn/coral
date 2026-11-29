/*!
    \file       ora_dbm.cpp
    \brief      Oracle OCCI database manager implementation
    \author     seadog.ahn@gmail.com
    \date       2007-2026
*/

#include "ora_dbm.h"

#if CORAL_HAS_ORACLE

#include "alarm_controller.h"
#include "config.h"
#include "log_manager.h"
#include "scope_guard.h"
#include "utility.h"

#include <chrono>
#include <sstream>
#include <thread>

namespace coral {

int db_any_data_set_t::col_name_pos(const std::string& col_name) const {
    for (size_t i = 0; i < col_meta_data.size(); ++i) {
        if (col_name == col_meta_data[i].getString(oracle::occi::MetaData::ATTR_NAME)) {
            return static_cast<int>(i + 1);
        }
    }
    return -1;
}

ora_dbm::ora_dbm(const std::string& user,
                 const std::string& password,
                 const std::string& db_name,
                 oracle::occi::Environment::Mode mode) {
    connect_to_db(user, password, db_name, mode);
}

ora_dbm::~ora_dbm() {
    disconnect_from_db();
}

void ora_dbm::connect_to_db(const std::string& user,
                            const std::string& password,
                            const std::string& db_name,
                            oracle::occi::Environment::Mode mode) {
    constexpr int max_attempts = 6;
    for (int attempt = 1; attempt <= max_attempts; ++attempt) {
        try {
            environment_p_ = oracle::occi::Environment::createEnvironment("KO16KSC5601", "UTF8", mode);
            connection_p_ = environment_p_->createConnection(user, password, db_name);
            return;
        } catch (const oracle::occi::SQLException& error) {
            if (environment_p_) {
                oracle::occi::Environment::terminateEnvironment(environment_p_);
                environment_p_ = nullptr;
            }
            const std::string err_msg = format_string(
                "Oracle connect error %d: %s", error.getErrorCode(), error.getMessage().c_str());
            if (attempt < max_attempts) {
                std::this_thread::sleep_for(std::chrono::seconds(2));
            } else {
                throw database_error(err_msg);
            }
        }
    }
}

void ora_dbm::disconnect_from_db() noexcept {
    try {
        if (environment_p_ && connection_p_) {
            environment_p_->terminateConnection(connection_p_);
            connection_p_ = nullptr;
        }
        if (environment_p_) {
            oracle::occi::Environment::terminateEnvironment(environment_p_);
            environment_p_ = nullptr;
        }
    } catch (...) {
    }
}

oracle::occi::MetaData ora_dbm::get_metadata(const std::string& table_name) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!connection_p_) {
        throw database_error("Oracle connection is not established");
    }
    return connection_p_->getMetaData(table_name, oracle::occi::MetaData::PTYPE_TABLE);
}

void ora_dbm::execute_query(const std::string& query) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!connection_p_) {
        throw database_error("Oracle connection is not established");
    }
    alarm_controller alarm(config::instance()->get_int("DB_PRC_LIMIT_TIME", 60));
    elapsed_time et;

    oracle::occi::Statement* stmt = nullptr;
    CORAL_DEFER(if (stmt && connection_p_) connection_p_->terminateStatement(stmt));

    try {
        stmt = connection_p_->createStatement(query);
        stmt->executeUpdate();
        alarm.check_timeout();
    } catch (const oracle::occi::SQLException& error) {
        const std::string msg = format_string("Error number:%d:%s",
                                              error.getErrorCode(), error.getMessage().c_str());
        log_manager::write(app_name(), msg);
        throw database_error(msg);
    } catch (const std::exception& error) {
        log_manager::write(app_name(), error.what());
        throw;
    }

    log_manager::write(app_name(), format_string("Message:DONE,ElapsedTime:%.6lf", et.sec()));
}

void ora_dbm::execute_query(const std::string& query, db_data_set_t& db_data_set) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!connection_p_) {
        throw database_error("Oracle connection is not established");
    }
    alarm_controller alarm(config::instance()->get_int("DB_PRC_LIMIT_TIME", 60));
    elapsed_time et;

    oracle::occi::Statement* stmt = nullptr;
    oracle::occi::ResultSet* rst = nullptr;
    CORAL_DEFER({
        if (rst && stmt) stmt->closeResultSet(rst);
        if (stmt && connection_p_) connection_p_->terminateStatement(stmt);
    });

    try {
        stmt = connection_p_->createStatement(query);
        stmt->executeQuery();
        rst = stmt->getResultSet();
        get_result(*rst, db_data_set);
        alarm.check_timeout();
    } catch (const oracle::occi::SQLException& error) {
        const std::string msg = format_string("Error number:%d:%s",
                                              error.getErrorCode(), error.getMessage().c_str());
        log_manager::write(app_name(), msg);
        throw database_error(msg);
    } catch (const std::exception& error) {
        log_manager::write(app_name(), error.what());
        throw;
    }

    log_manager::write(app_name(), format_string("Message:DONE,ElapsedTime:%.6lf", et.sec()));
}

void ora_dbm::get_result(oracle::occi::ResultSet& rst, db_data_set_t& db_data_set) {
    db_data_set.clear();
    const auto meta_data = rst.getColumnListMetaData();
    db_data_set.col_names.reserve(meta_data.size());
    for (size_t i = 0; i < meta_data.size(); ++i) {
        db_data_set.col_names.push_back(meta_data[i].getString(oracle::occi::MetaData::ATTR_NAME));
        const auto type = meta_data[i].getInt(oracle::occi::MetaData::ATTR_DATA_TYPE);
        const auto size = meta_data[i].getInt(oracle::occi::MetaData::ATTR_DATA_SIZE);
        if (type == oracle::occi::OCCISTRING || type == oracle::occi::OCCICHAR ||
            type == oracle::occi::OCCI_SQLT_CHR || type == oracle::occi::OCCI_SQLT_STR ||
            type == oracle::occi::OCCI_SQLT_VCS) {
            rst.setMaxColumnSize(static_cast<unsigned int>(i + 1), size);
        } else if (type == oracle::occi::OCCI_SQLT_LNG) {
            rst.setMaxColumnSize(static_cast<unsigned int>(i + 1), 32767);
        }
    }

    while (rst.next()) {
        db_data_set_t::row_record_t row;
        row.reserve(meta_data.size());
        for (size_t i = 0; i < meta_data.size(); ++i) {
            row.push_back(value_to_string(rst, i + 1,
                                          meta_data[i].getInt(oracle::occi::MetaData::ATTR_DATA_TYPE)));
        }
        db_data_set.data_container.push_back(std::move(row));
    }
}

void ora_dbm::execute_query(const std::string& query, db_any_data_set_t& db_any_data_set) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!connection_p_) {
        throw database_error("Oracle connection is not established");
    }
    alarm_controller alarm(config::instance()->get_int("DB_PRC_LIMIT_TIME", 60));
    elapsed_time et;

    oracle::occi::Statement* stmt = nullptr;
    oracle::occi::ResultSet* rst = nullptr;
    CORAL_DEFER({
        if (rst && stmt) stmt->closeResultSet(rst);
        if (stmt && connection_p_) connection_p_->terminateStatement(stmt);
    });

    try {
        stmt = connection_p_->createStatement(query);
        stmt->executeQuery();
        rst = stmt->getResultSet();
        get_result(*rst, db_any_data_set);
        alarm.check_timeout();
    } catch (const oracle::occi::SQLException& error) {
        const std::string msg = format_string("Error number:%d:%s",
                                              error.getErrorCode(), error.getMessage().c_str());
        log_manager::write(app_name(), msg);
        throw database_error(msg);
    } catch (const std::exception& error) {
        log_manager::write(app_name(), error.what());
        throw;
    }

    log_manager::write(app_name(), format_string("Message:DONE,ElapsedTime:%.6lf", et.sec()));
}

void ora_dbm::get_result(oracle::occi::ResultSet& rst, db_any_data_set_t& db_any_data_set) {
    db_any_data_set.clear();
    db_any_data_set.col_meta_data = rst.getColumnListMetaData();
    const auto& meta_data = db_any_data_set.col_meta_data;
    for (size_t i = 0; i < meta_data.size(); ++i) {
        const auto type = meta_data[i].getInt(oracle::occi::MetaData::ATTR_DATA_TYPE);
        const auto size = meta_data[i].getInt(oracle::occi::MetaData::ATTR_DATA_SIZE);
        if (type == oracle::occi::OCCISTRING || type == oracle::occi::OCCICHAR ||
            type == oracle::occi::OCCI_SQLT_CHR || type == oracle::occi::OCCI_SQLT_STR ||
            type == oracle::occi::OCCI_SQLT_VCS) {
            rst.setMaxColumnSize(static_cast<unsigned int>(i + 1), size);
        } else if (type == oracle::occi::OCCI_SQLT_LNG) {
            rst.setMaxColumnSize(static_cast<unsigned int>(i + 1), 32767);
        }
    }

    while (rst.next()) {
        db_any_data_set_t::row_record_t row;
        row.reserve(meta_data.size());
        for (size_t i = 0; i < meta_data.size(); ++i) {
            row.push_back(value_to_any(rst, i + 1,
                                       meta_data[i].getInt(oracle::occi::MetaData::ATTR_DATA_TYPE)));
        }
        db_any_data_set.data_container.push_back(std::move(row));
    }
}

std::string ora_dbm::value_to_string(oracle::occi::ResultSet& rst, size_t pos, int type) {
    const auto idx = static_cast<unsigned int>(pos);
    switch (type) {
    case oracle::occi::OCCIBOOL:
    case oracle::occi::OCCIINT:       return std::to_string(rst.getInt(idx));
    case oracle::occi::OCCIROWID:     return std::to_string(rst.getUInt(idx));
    case oracle::occi::OCCINUMBER:
    case oracle::occi::OCCI_SQLT_NUM:
    case oracle::occi::OCCIFLOAT:
    case oracle::occi::OCCIBFLOAT:
    case oracle::occi::OCCIBDOUBLE:
    case oracle::occi::OCCIIBFLOAT:
    case oracle::occi::OCCIIBDOUBLE:
    case oracle::occi::OCCIDOUBLE:    return std::to_string(rst.getDouble(idx));
    case oracle::occi::OCCISTRING:
    case oracle::occi::OCCI_SQLT_CHR:
    case oracle::occi::OCCI_SQLT_STR:
    case oracle::occi::OCCI_SQLT_LNG:
    case oracle::occi::OCCI_SQLT_VCS:
    case oracle::occi::OCCICHAR:      return rst.getString(idx);
    case oracle::occi::OCCIDATE:
    case oracle::occi::OCCI_SQLT_DAT: return rst.getDate(idx).toText("YYYY/MM/DD HH24:MI:SS");
    case oracle::occi::OCCIBLOB:
    case oracle::occi::OCCI_SQLT_BLOB: return blob_to_string(rst.getBlob(idx));
    case oracle::occi::OCCICLOB:
    case oracle::occi::OCCI_SQLT_CLOB: return clob_to_string(rst.getClob(idx));
    default: return {};
    }
}

std::string ora_dbm::blob_to_string(oracle::occi::Blob blob) {
    if (blob.isNull()) return {};
    if (!blob.isOpen()) blob.open(oracle::occi::OCCI_LOB_READONLY);
    const unsigned int size = blob.length();
    std::string str;
    if (size > 0) {
        str.resize(size);
        oracle::occi::Stream* instream = blob.getStream(1, 0);
        instream->readBuffer(&str[0], size);
        blob.closeStream(instream);
    }
    if (blob.isOpen()) blob.close();
    return str;
}

std::string ora_dbm::clob_to_string(oracle::occi::Clob clob) {
    if (clob.isNull()) return {};
    if (!clob.isOpen()) clob.open(oracle::occi::OCCI_LOB_READONLY);
    size_t size = clob.length();
    if (to_upper_string(clob.getCharSetId()) == "KO16KSC5601") {
        size *= 2;
    }
    std::string str;
    if (size > 0) {
        std::vector<char> arr(size + 1, '\0');
        oracle::occi::Stream* instream = clob.getStream(1, 0);
        instream->readBuffer(arr.data(), static_cast<unsigned int>(size));
        clob.closeStream(instream);
        str.assign(arr.data());
    }
    if (clob.isOpen()) clob.close();
    return str;
}

std::any ora_dbm::value_to_any(oracle::occi::ResultSet& rst, size_t pos, int type) {
    const auto idx = static_cast<unsigned int>(pos);
    switch (type) {
    case oracle::occi::OCCIBOOL:
    case oracle::occi::OCCIINT:       return rst.getInt(idx);
    case oracle::occi::OCCIROWID:     return rst.getUInt(idx);
    case oracle::occi::OCCINUMBER:
    case oracle::occi::OCCI_SQLT_NUM:
    case oracle::occi::OCCIFLOAT:
    case oracle::occi::OCCIBFLOAT:
    case oracle::occi::OCCIBDOUBLE:
    case oracle::occi::OCCIIBFLOAT:
    case oracle::occi::OCCIIBDOUBLE:
    case oracle::occi::OCCIDOUBLE:    return rst.getDouble(idx);
    case oracle::occi::OCCISTRING:
    case oracle::occi::OCCI_SQLT_CHR:
    case oracle::occi::OCCI_SQLT_STR:
    case oracle::occi::OCCI_SQLT_LNG:
    case oracle::occi::OCCI_SQLT_VCS:
    case oracle::occi::OCCICHAR:      return rst.getString(idx);
    case oracle::occi::OCCIDATE:
    case oracle::occi::OCCI_SQLT_DAT: return rst.getDate(idx);
    case oracle::occi::OCCIBLOB:
    case oracle::occi::OCCI_SQLT_BLOB: return rst.getBlob(idx);
    case oracle::occi::OCCICLOB:
    case oracle::occi::OCCI_SQLT_CLOB: return rst.getClob(idx);
    default: return std::any{};
    }
}

std::string ora_dbm::any_ora_type_to_string(const std::any& val, int type) {
    switch (type) {
    case oracle::occi::OCCIBOOL:
    case oracle::occi::OCCIINT:       return std::to_string(std::any_cast<int>(val));
    case oracle::occi::OCCIROWID:     return std::to_string(std::any_cast<unsigned int>(val));
    case oracle::occi::OCCINUMBER:
    case oracle::occi::OCCI_SQLT_NUM:
    case oracle::occi::OCCIFLOAT:
    case oracle::occi::OCCIBFLOAT:
    case oracle::occi::OCCIBDOUBLE:
    case oracle::occi::OCCIIBFLOAT:
    case oracle::occi::OCCIIBDOUBLE:
    case oracle::occi::OCCIDOUBLE:    return std::to_string(std::any_cast<double>(val));
    case oracle::occi::OCCISTRING:
    case oracle::occi::OCCI_SQLT_CHR:
    case oracle::occi::OCCI_SQLT_STR:
    case oracle::occi::OCCI_SQLT_LNG:
    case oracle::occi::OCCI_SQLT_VCS:
    case oracle::occi::OCCICHAR:      return std::any_cast<std::string>(val);
    case oracle::occi::OCCIDATE:
    case oracle::occi::OCCI_SQLT_DAT: return std::any_cast<oracle::occi::Date>(val).toText("YYYY/MM/DD HH24:MI:SS");
    case oracle::occi::OCCIBLOB:
    case oracle::occi::OCCI_SQLT_BLOB: return blob_to_string(std::any_cast<oracle::occi::Blob>(val));
    case oracle::occi::OCCICLOB:
    case oracle::occi::OCCI_SQLT_CLOB: return clob_to_string(std::any_cast<oracle::occi::Clob>(val));
    default: return {};
    }
}

void ora_dbm::set_max_param_size(oracle::occi::Statement& stmt,
                                 const db_any_data_set_t::col_meta_t& metadata) {
    for (size_t i = 0; i < metadata.size(); ++i) {
        const auto type = metadata[i].getInt(oracle::occi::MetaData::ATTR_DATA_TYPE);
        const auto size = metadata[i].getInt(oracle::occi::MetaData::ATTR_DATA_SIZE);
        if (type == oracle::occi::OCCISTRING || type == oracle::occi::OCCICHAR ||
            type == oracle::occi::OCCI_SQLT_CHR || type == oracle::occi::OCCI_SQLT_STR ||
            type == oracle::occi::OCCI_SQLT_VCS) {
            stmt.setMaxParamSize(static_cast<unsigned int>(i + 1), size);
        } else if (type == oracle::occi::OCCI_SQLT_LNG) {
            stmt.setMaxParamSize(static_cast<unsigned int>(i + 1), 32767);
        }
    }
}

void ora_dbm::set_param_value(oracle::occi::Statement& stmt,
                              const db_any_data_set_t::col_meta_t& metadata,
                              const db_any_data_set_t::row_record_t& records) {
    for (size_t i = 0; i < records.size(); ++i) {
        const auto idx = static_cast<unsigned int>(i + 1);
        switch (metadata[i].getInt(oracle::occi::MetaData::ATTR_DATA_TYPE)) {
        case oracle::occi::OCCIBOOL:
        case oracle::occi::OCCIINT:       stmt.setInt(idx, std::any_cast<int>(records[i])); break;
        case oracle::occi::OCCIROWID:     stmt.setUInt(idx, std::any_cast<unsigned int>(records[i])); break;
        case oracle::occi::OCCINUMBER:
        case oracle::occi::OCCI_SQLT_NUM:
        case oracle::occi::OCCIFLOAT:
        case oracle::occi::OCCIBFLOAT:
        case oracle::occi::OCCIBDOUBLE:
        case oracle::occi::OCCIIBFLOAT:
        case oracle::occi::OCCIIBDOUBLE:
        case oracle::occi::OCCIDOUBLE:    stmt.setDouble(idx, std::any_cast<double>(records[i])); break;
        case oracle::occi::OCCISTRING:
        case oracle::occi::OCCI_SQLT_CHR:
        case oracle::occi::OCCI_SQLT_STR:
        case oracle::occi::OCCI_SQLT_LNG:
        case oracle::occi::OCCI_SQLT_VCS:
        case oracle::occi::OCCICHAR:      stmt.setString(idx, std::any_cast<std::string>(records[i])); break;
        case oracle::occi::OCCIDATE:
        case oracle::occi::OCCI_SQLT_DAT: stmt.setDate(idx, std::any_cast<oracle::occi::Date>(records[i])); break;
        case oracle::occi::OCCIBLOB:
        case oracle::occi::OCCI_SQLT_BLOB: stmt.setBlob(idx, std::any_cast<oracle::occi::Blob>(records[i])); break;
        case oracle::occi::OCCICLOB:
        case oracle::occi::OCCI_SQLT_CLOB: stmt.setClob(idx, std::any_cast<oracle::occi::Clob>(records[i])); break;
        default: break;
        }
    }
}

void ora_dbm::print_metadata(std::ostream& os, const oracle::occi::MetaData& meta_data) {
    os << "Object ID        :" << meta_data.getUInt(oracle::occi::MetaData::ATTR_OBJ_ID) << '\n'
       << "Name             :" << meta_data.getString(oracle::occi::MetaData::ATTR_OBJ_NAME) << '\n'
       << "Schema           :" << meta_data.getString(oracle::occi::MetaData::ATTR_OBJ_SCHEMA) << '\n'
       << "Number of Columns:" << meta_data.getInt(oracle::occi::MetaData::ATTR_NUM_COLS) << '\n'
       << "ColumnName,DataType,DataSize,Null\n";
    for (const auto& e : meta_data.getVector(oracle::occi::MetaData::ATTR_LIST_COLUMNS)) {
        os << e.getString(oracle::occi::MetaData::ATTR_NAME) << ','
           << get_col_data_type_name(e.getInt(oracle::occi::MetaData::ATTR_DATA_TYPE)) << ','
           << e.getInt(oracle::occi::MetaData::ATTR_DATA_SIZE) << ','
           << e.getBoolean(oracle::occi::MetaData::ATTR_IS_NULL) << '\n';
    }
}

std::string ora_dbm::get_col_data_type_name(int type) {
    switch (type) {
    case oracle::occi::OCCI_SQLT_CHR:  return "VARCHAR2";
    case oracle::occi::OCCI_SQLT_NUM:  return "NUMBER";
    case oracle::occi::OCCIINT:        return "INTEGER";
    case oracle::occi::OCCIFLOAT:      return "FLOAT";
    case oracle::occi::OCCIDOUBLE:     return "DOUBLE";
    case oracle::occi::OCCISTRING:     return "STRING";
    case oracle::occi::OCCIDATE:
    case oracle::occi::OCCI_SQLT_DAT:  return "DATE";
    case oracle::occi::OCCICLOB:
    case oracle::occi::OCCI_SQLT_CLOB: return "CLOB";
    case oracle::occi::OCCIBLOB:
    case oracle::occi::OCCI_SQLT_BLOB: return "BLOB";
    default: return "OTHER";
    }
}

std::string ora_dbm::bind_param_string(size_t n, size_t offset) {
    std::ostringstream oss;
    if (n > 0) {
        oss << ':' << (1 + offset);
        for (size_t i = 2 + offset; i <= n + offset; ++i) {
            oss << ", :" << i;
        }
    }
    return oss.str();
}

} // namespace coral

#endif // CORAL_HAS_ORACLE
