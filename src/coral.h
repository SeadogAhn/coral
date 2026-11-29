/*!
    \file       coral.h
    \brief      Master umbrella header for Coral C++17 Common Core Library (v2.0)
    \author     seadog.ahn@gmail.com
    \date       2007-2026
*/

#ifndef __CORAL_H__
#define __CORAL_H__

// Generated system & optional-feature configuration
#include "coral_config.h"

// Core foundation
#include "platform.h"
#include "version.h"
#include "defines.h"
#include "variables.h"
#include "exception.h"
#include "result.h"
#include "scope_guard.h"

// Types, matrices & binary serialization buffer
#include "byte_buffer.h"
#include "types.h"

// Utilities (string, encoding, SHA-256, datetime, rate limiter, UUID/Snowflake, CLI parser)
#include "encoding.h"
#include "datetime.h"
#include "id_generator.h"
#include "cli_parser.h"
#include "utility.h"

// Structured data & caching
#include "json.h"
#include "csv.h"
#include "xml.h"
#include "lru_cache.h"

// Concurrency & async primitives
#include "thread.h"
#include "thread_lock.h"
#include "blocking_queue.h"
#include "sync_primitives.h"
#include "thread_pool.h"
#include "timer_scheduler.h"
#include "event_bus.h"
#include "object_pool.h"

// System runtime, config, logging, process, diagnostics & signal handling
#include "config.h"
#include "log_manager.h"
#include "alarm_controller.h"
#include "process_runner.h"
#include "sys_info.h"
#include "signal_handler.h"

// File I/O, directory watcher & large-file transfer engine
#include "file_object.h"
#include "file_watcher.h"
#include "file_trans.h"

// Cross-platform TCP networking
#include "net_interface.h"
#include "net_client.h"
#include "net_server.h"

// Generic connection pool & optional third-party SDK adapters
#include "connection_pool.h"

#if CORAL_HAS_ORACLE
    #include "ora_dbm.h"
#endif

#if CORAL_HAS_VECTORDB
    #include "vec_dbm.h"
#endif

#endif // __CORAL_H__
