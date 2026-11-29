/*!
    \file       vec_dbm.h
    \brief      Actian Vector / Ingres IIAPI database manager (compiled when CORAL_HAS_VECTORDB == 1)
    \author     seadog.ahn@gmail.com
    \date       2007-2026
*/

#ifndef __CORAL_VEC_DBM_H__
#define __CORAL_VEC_DBM_H__

#include "types.h"

#if CORAL_HAS_VECTORDB

#include "iiapi.h"
#include <ostream>
#include <string>

namespace coral {

struct varchar {
    short length = 0;
    char value[1024]{};
};

class CORAL_API vec_dbm {
public:
    explicit vec_dbm(const std::string& db_name,
                     const std::string& user = "",
                     const std::string& pass = "");
    virtual ~vec_dbm();

    vec_dbm(const vec_dbm&) = delete;
    vec_dbm& operator=(const vec_dbm&) = delete;

    virtual void select(const std::string& query_str, std::ostream& os);
    virtual void select(const std::string& query_str, db_data_set_t& db_data_set);
    virtual void query(const std::string& query_str);
    virtual void insert(const std::string& query_str, db_data_set_t& db_data_set);

    void cancel();
    void rollback();
    void commit();
    void autocommit_on();
    void autocommit_off();

protected:
    void exec_statement(const std::string& query_str);
    void query_info();
    virtual void get_descriptor(std::ostream& os);
    virtual void get_descriptor(db_data_set_t::col_field_t& col_names);
    virtual void get_columns(std::ostream& os);
    virtual void get_columns(db_data_set_t::data_container_t& data_container);

    std::string convert_data_to_string(IIAPI_DESCRIPTOR& desc, IIAPI_DATAVALUE& col_data) noexcept;
    std::string convert_date_time_to_string(IIAPI_DESCRIPTOR& desc, II_PTR value_ptr) noexcept;

    IIAPI_STATUS connect(const std::string& db_name = "",
                         const std::string& user = "",
                         const std::string& pass = "");
    IIAPI_STATUS disconn();
    void init();
    void terminate();
    void abort();
    void close();
    void check_qinfo();
    void wait(IIAPI_GENPARM& gen_parm);
    void check_error(IIAPI_GENPARM& gen_parm);

    std::string db_;
    std::string user_;
    std::string password_;

    II_PTR env_handle_  = nullptr;
    II_PTR conn_handle_ = nullptr;
    II_PTR tran_handle_ = nullptr;
    II_PTR stmt_handle_ = nullptr;

    IIAPI_QUERYPARM    query_parm_{};
    IIAPI_GETDESCRPARM get_descr_parm_{};
    IIAPI_GETCOLPARM   get_col_parm_{};
    IIAPI_GETQINFOPARM get_qinfo_parm_{};
};

} // namespace coral

#endif // CORAL_HAS_VECTORDB
#endif // __CORAL_VEC_DBM_H__
