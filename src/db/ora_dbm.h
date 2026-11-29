/*!
    \file       ora_dbm.h
    \brief      Oracle OCCI database manager (compiled when CORAL_HAS_ORACLE == 1)
    \author     seadog.ahn@gmail.com
    \date       2007-2026
*/

#ifndef __CORAL_ORA_DBM_H__
#define __CORAL_ORA_DBM_H__

#include "types.h"

#if CORAL_HAS_ORACLE

#include "occi.h"
#include <any>
#include <mutex>
#include <ostream>
#include <string>
#include <vector>

namespace coral {

struct CORAL_API db_any_data_set_t {
    using ora_meta_data_t  = oracle::occi::MetaData;
    using col_meta_t       = std::vector<ora_meta_data_t>;
    using value_type       = std::any;
    using row_record_t     = std::vector<value_type>;
    using data_container_t = std::vector<row_record_t>;

    col_meta_t       col_meta_data;
    data_container_t data_container;

    int col_name_pos(const std::string& col_name) const;
    size_t col_size() const noexcept { return col_meta_data.size(); }
    size_t row_size() const noexcept { return data_container.size(); }
    void clear() noexcept {
        col_meta_data.clear();
        data_container.clear();
    }
    bool empty() const noexcept { return col_meta_data.empty() || data_container.empty(); }
};

class CORAL_API ora_dbm {
public:
    ora_dbm(const ora_dbm&) = delete;
    ora_dbm& operator=(const ora_dbm&) = delete;
    ora_dbm() = default;

    ora_dbm(const std::string& user,
            const std::string& password,
            const std::string& db_name,
            oracle::occi::Environment::Mode mode = oracle::occi::Environment::THREADED_MUTEXED);
    virtual ~ora_dbm();

    oracle::occi::MetaData get_metadata(const std::string& table_name);
    void print_metadata(std::ostream& os, const oracle::occi::MetaData& data);

    void execute_query(const std::string& query);
    void execute_query(const std::string& query, db_data_set_t& db_data_set);
    void get_result(oracle::occi::ResultSet& rst, db_data_set_t& db_data_set);

    void execute_query(const std::string& query, db_any_data_set_t& db_any_data_set);
    void get_result(oracle::occi::ResultSet& rst, db_any_data_set_t& db_any_data_set);

protected:
    void connect_to_db(const std::string& user,
                       const std::string& password,
                       const std::string& db_name,
                       oracle::occi::Environment::Mode mode);
    void disconnect_from_db() noexcept;

    oracle::occi::Environment* environment_p_ = nullptr;
    oracle::occi::Connection*  connection_p_  = nullptr;
    mutable std::mutex mutex_;

    std::string value_to_string(oracle::occi::ResultSet& rst, size_t pos, int type);
    std::string blob_to_string(oracle::occi::Blob blob);
    std::string clob_to_string(oracle::occi::Clob clob);

    void set_max_param_size(oracle::occi::Statement& stmt,
                            const db_any_data_set_t::col_meta_t& metadata);
    void set_param_value(oracle::occi::Statement& stmt,
                         const db_any_data_set_t::col_meta_t& metadata,
                         const db_any_data_set_t::row_record_t& records);

    std::string any_ora_type_to_string(const std::any& val, int type);
    std::any value_to_any(oracle::occi::ResultSet& rst, size_t pos, int type);
    std::string get_col_data_type_name(int type);
    std::string bind_param_string(size_t n, size_t offset = 0);
};

} // namespace coral

#endif // CORAL_HAS_ORACLE
#endif // __CORAL_ORA_DBM_H__
