#include "ClusterUploadStore.h"

#include <Windows.h>
#include <sqlext.h>

#include <sstream>

namespace
{
std::string EscapeSql(const std::string& value)
{
	std::string escaped;
	escaped.reserve(value.size() + 8);

	for (const char character : value)
	{
		if (character == '\'')
		{
			escaped += "''";
		}
		else
		{
			escaped += character;
		}
	}

	return escaped;
}

void AppendDiagnostics(
	const SQLSMALLINT handle_type,
	const SQLHANDLE handle,
	std::vector<std::string>* errors,
	const std::string& context)
{
	if (errors == nullptr)
	{
		return;
	}

	SQLCHAR sql_state[6] = {};
	SQLCHAR message[1024] = {};
	SQLINTEGER native_error = 0;
	SQLSMALLINT message_length = 0;

	for (SQLSMALLINT record = 1;
		 SQLGetDiagRecA(handle_type, handle, record, sql_state, &native_error, message, sizeof(message), &message_length)
		 == SQL_SUCCESS;
		 ++record)
	{
		std::ostringstream stream;
		stream << context << " [" << sql_state << "] " << message;
		errors->push_back(stream.str());
	}
}

struct OdbcConnection
{
	SQLHENV environment = SQL_NULL_HENV;
	SQLHDBC connection = SQL_NULL_HDBC;

	~OdbcConnection()
	{
		if (connection != SQL_NULL_HDBC)
		{
			SQLDisconnect(connection);
			SQLFreeHandle(SQL_HANDLE_DBC, connection);
			connection = SQL_NULL_HDBC;
		}

		if (environment != SQL_NULL_HENV)
		{
			SQLFreeHandle(SQL_HANDLE_ENV, environment);
			environment = SQL_NULL_HENV;
		}
	}
};

bool Connect(
	const ExoItems::MySqlConnectionSettings& settings,
	OdbcConnection& out_connection,
	std::vector<std::string>* errors)
{
	if (SQLAllocHandle(SQL_HANDLE_ENV, SQL_NULL_HANDLE, &out_connection.environment) != SQL_SUCCESS)
	{
		if (errors != nullptr)
		{
			errors->push_back("Failed to allocate ODBC environment handle");
		}

		return false;
	}

	if (SQLSetEnvAttr(out_connection.environment, SQL_ATTR_ODBC_VERSION, reinterpret_cast<SQLPOINTER>(SQL_OV_ODBC3), 0)
		!= SQL_SUCCESS)
	{
		AppendDiagnostics(SQL_HANDLE_ENV, out_connection.environment, errors, "Failed to configure ODBC version");
		return false;
	}

	if (SQLAllocHandle(SQL_HANDLE_DBC, out_connection.environment, &out_connection.connection) != SQL_SUCCESS)
	{
		AppendDiagnostics(SQL_HANDLE_ENV, out_connection.environment, errors, "Failed to allocate ODBC connection handle");
		return false;
	}

	SQLSetConnectAttr(
		out_connection.connection,
		SQL_LOGIN_TIMEOUT,
		reinterpret_cast<SQLPOINTER>(static_cast<intptr_t>(settings.connection_timeout_seconds)),
		0);

	std::ostringstream connection_string;
	connection_string
		<< "DRIVER={" << settings.driver << "};"
		<< "SERVER=" << settings.host << ";"
		<< "PORT=" << settings.port << ";"
		<< "DATABASE=" << settings.database << ";"
		<< "USER=" << settings.username << ";"
		<< "PASSWORD=" << settings.password << ";"
		<< "OPTION=3;";

	SQLCHAR output_buffer[1024] = {};
	SQLSMALLINT output_length = 0;
	const SQLRETURN connect_result = SQLDriverConnectA(
		out_connection.connection,
		nullptr,
		reinterpret_cast<SQLCHAR*>(const_cast<char*>(connection_string.str().c_str())),
		SQL_NTS,
		output_buffer,
		sizeof(output_buffer),
		&output_length,
		SQL_DRIVER_NOPROMPT);

	if (!SQL_SUCCEEDED(connect_result))
	{
		AppendDiagnostics(SQL_HANDLE_DBC, out_connection.connection, errors, "Failed to connect to MySQL");
		return false;
	}

	return true;
}

bool ExecuteStatement(
	SQLHDBC connection,
	const std::string& sql,
	std::vector<std::string>* errors,
	const std::string& context)
{
	SQLHSTMT statement = SQL_NULL_HSTMT;
	if (SQLAllocHandle(SQL_HANDLE_STMT, connection, &statement) != SQL_SUCCESS)
	{
		AppendDiagnostics(SQL_HANDLE_DBC, connection, errors, context + ": allocate statement");
		return false;
	}

	const SQLRETURN result = SQLExecDirectA(statement, reinterpret_cast<SQLCHAR*>(const_cast<char*>(sql.c_str())), SQL_NTS);
	if (!SQL_SUCCEEDED(result))
	{
		AppendDiagnostics(SQL_HANDLE_STMT, statement, errors, context);
		SQLFreeHandle(SQL_HANDLE_STMT, statement);
		return false;
	}

	SQLFreeHandle(SQL_HANDLE_STMT, statement);
	return true;
}

std::string ReadColumnString(SQLHSTMT statement, SQLUSMALLINT column)
{
	std::string value;
	char buffer[4096];
	SQLLEN indicator = 0;

	while (true)
	{
		const SQLRETURN result =
			SQLGetData(statement, column, SQL_C_CHAR, buffer, sizeof(buffer), &indicator);
		if (result == SQL_NO_DATA || indicator == SQL_NULL_DATA)
		{
			break;
		}

		if (!SQL_SUCCEEDED(result) && result != SQL_SUCCESS_WITH_INFO)
		{
			break;
		}

		if (indicator > 0)
		{
			const size_t bytes_to_append =
				indicator == SQL_NO_TOTAL || indicator >= static_cast<SQLLEN>(sizeof(buffer))
				? sizeof(buffer) - 1
				: static_cast<size_t>(indicator);
			value.append(buffer, bytes_to_append);
		}
		else
		{
			break;
		}

		if (result == SQL_SUCCESS)
		{
			break;
		}
	}

	return value;
}
} // namespace

namespace ExoItems
{
void ClusterUploadStore::Configure(const MySqlConnectionSettings& connection_settings)
{
	std::lock_guard<std::mutex> lock(mutex_);
	connection_settings_ = connection_settings;
}

bool ClusterUploadStore::EnsureSchema(std::vector<std::string>* errors) const
{
	const MySqlConnectionSettings settings = GetConnectionSettings();
	if (!settings.enabled)
	{
		return false;
	}

	OdbcConnection connection;
	if (!Connect(settings, connection, errors))
	{
		return false;
	}

	const std::string table_name = GetQualifiedTableName("cluster_uploads");
	std::ostringstream schema_sql;
	schema_sql
		<< "CREATE TABLE IF NOT EXISTS `" << table_name << "` ("
		<< "id BIGINT UNSIGNED NOT NULL AUTO_INCREMENT PRIMARY KEY,"
		<< "steam_id BIGINT UNSIGNED NOT NULL,"
		<< "source_server VARCHAR(64) NOT NULL,"
		<< "source_map VARCHAR(128) NOT NULL,"
		<< "blueprint VARCHAR(512) NOT NULL,"
		<< "item_name VARCHAR(255) NOT NULL,"
		<< "payload LONGTEXT NOT NULL,"
		<< "uploaded_at_utc BIGINT UNSIGNED NOT NULL,"
		<< "expires_at_utc BIGINT UNSIGNED NULL,"
		<< "INDEX idx_steam_id (steam_id),"
		<< "INDEX idx_uploaded_at (uploaded_at_utc)"
		<< ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4";

	return ExecuteStatement(connection.connection, schema_sql.str(), errors, "Failed to create upload schema");
}

bool ClusterUploadStore::PurgeExpired(const uint64_t now_utc, std::vector<std::string>* errors) const
{
	const MySqlConnectionSettings settings = GetConnectionSettings();
	if (!settings.enabled)
	{
		return false;
	}

	OdbcConnection connection;
	if (!Connect(settings, connection, errors))
	{
		return false;
	}

	const std::string table_name = GetQualifiedTableName("cluster_uploads");
	std::ostringstream sql;
	sql
		<< "DELETE FROM `" << table_name << "` "
		<< "WHERE expires_at_utc IS NOT NULL AND expires_at_utc > 0 AND expires_at_utc <= " << now_utc;

	return ExecuteStatement(connection.connection, sql.str(), errors, "Failed to purge expired uploads");
}

bool ClusterUploadStore::StoreUploadedItem(const StoredUploadRecord& record, std::vector<std::string>* errors) const
{
	const MySqlConnectionSettings settings = GetConnectionSettings();
	if (!settings.enabled)
	{
		return false;
	}

	OdbcConnection connection;
	if (!Connect(settings, connection, errors))
	{
		return false;
	}

	const std::string table_name = GetQualifiedTableName("cluster_uploads");
	std::ostringstream sql;
	sql
		<< "INSERT INTO `" << table_name << "` "
		<< "(steam_id, source_server, source_map, blueprint, item_name, payload, uploaded_at_utc, expires_at_utc) VALUES ("
		<< record.steam_id << ","
		<< "'" << EscapeSql(record.source_server) << "',"
		<< "'" << EscapeSql(record.source_map) << "',"
		<< "'" << EscapeSql(record.blueprint) << "',"
		<< "'" << EscapeSql(record.item_name) << "',"
		<< "'" << EscapeSql(record.payload) << "',"
		<< record.uploaded_at_utc << ",";

	if (record.has_expiration)
	{
		sql << record.expires_at_utc;
	}
	else
	{
		sql << "NULL";
	}

	sql << ")";

	return ExecuteStatement(connection.connection, sql.str(), errors, "Failed to store uploaded item");
}

std::vector<StoredUploadRecord> ClusterUploadStore::LoadPendingUploads(
	const uint64_t steam_id,
	std::vector<std::string>* errors) const
{
	std::vector<StoredUploadRecord> records;
	const MySqlConnectionSettings settings = GetConnectionSettings();
	if (!settings.enabled)
	{
		return records;
	}

	OdbcConnection connection;
	if (!Connect(settings, connection, errors))
	{
		return records;
	}

	SQLHSTMT statement = SQL_NULL_HSTMT;
	if (SQLAllocHandle(SQL_HANDLE_STMT, connection.connection, &statement) != SQL_SUCCESS)
	{
		AppendDiagnostics(SQL_HANDLE_DBC, connection.connection, errors, "Failed to allocate upload query statement");
		return records;
	}

	const std::string table_name = GetQualifiedTableName("cluster_uploads");
	std::ostringstream sql;
	sql
		<< "SELECT id, steam_id, source_server, source_map, blueprint, item_name, payload, uploaded_at_utc, expires_at_utc "
		<< "FROM `" << table_name << "` WHERE steam_id = " << steam_id << " ORDER BY id ASC";

	const SQLRETURN query_result =
		SQLExecDirectA(statement, reinterpret_cast<SQLCHAR*>(const_cast<char*>(sql.str().c_str())), SQL_NTS);
	if (!SQL_SUCCEEDED(query_result))
	{
		AppendDiagnostics(SQL_HANDLE_STMT, statement, errors, "Failed to query pending uploads");
		SQLFreeHandle(SQL_HANDLE_STMT, statement);
		return records;
	}

	while (SQLFetch(statement) == SQL_SUCCESS)
	{
		StoredUploadRecord record;
		record.id = std::stoull(ReadColumnString(statement, 1));
		record.steam_id = std::stoull(ReadColumnString(statement, 2));
		record.source_server = ReadColumnString(statement, 3);
		record.source_map = ReadColumnString(statement, 4);
		record.blueprint = ReadColumnString(statement, 5);
		record.item_name = ReadColumnString(statement, 6);
		record.payload = ReadColumnString(statement, 7);
		record.uploaded_at_utc = std::stoull(ReadColumnString(statement, 8));

		const std::string expires = ReadColumnString(statement, 9);
		if (!expires.empty())
		{
			record.has_expiration = true;
			record.expires_at_utc = std::stoull(expires);
		}

		records.push_back(std::move(record));
	}

	SQLFreeHandle(SQL_HANDLE_STMT, statement);
	return records;
}

bool ClusterUploadStore::DeleteUpload(const uint64_t id, std::vector<std::string>* errors) const
{
	const MySqlConnectionSettings settings = GetConnectionSettings();
	if (!settings.enabled)
	{
		return false;
	}

	OdbcConnection connection;
	if (!Connect(settings, connection, errors))
	{
		return false;
	}

	const std::string table_name = GetQualifiedTableName("cluster_uploads");
	std::ostringstream sql;
	sql << "DELETE FROM `" << table_name << "` WHERE id = " << id;

	return ExecuteStatement(connection.connection, sql.str(), errors, "Failed to delete uploaded item");
}

int ClusterUploadStore::CountPendingUploads(const uint64_t steam_id, std::vector<std::string>* errors) const
{
	const MySqlConnectionSettings settings = GetConnectionSettings();
	if (!settings.enabled)
	{
		return 0;
	}

	OdbcConnection connection;
	if (!Connect(settings, connection, errors))
	{
		return 0;
	}

	SQLHSTMT statement = SQL_NULL_HSTMT;
	if (SQLAllocHandle(SQL_HANDLE_STMT, connection.connection, &statement) != SQL_SUCCESS)
	{
		AppendDiagnostics(SQL_HANDLE_DBC, connection.connection, errors, "Failed to allocate count statement");
		return 0;
	}

	const std::string table_name = GetQualifiedTableName("cluster_uploads");
	std::ostringstream sql;
	sql << "SELECT COUNT(*) FROM `" << table_name << "` WHERE steam_id = " << steam_id;

	const SQLRETURN query_result =
		SQLExecDirectA(statement, reinterpret_cast<SQLCHAR*>(const_cast<char*>(sql.str().c_str())), SQL_NTS);
	if (!SQL_SUCCEEDED(query_result))
	{
		AppendDiagnostics(SQL_HANDLE_STMT, statement, errors, "Failed to count pending uploads");
		SQLFreeHandle(SQL_HANDLE_STMT, statement);
		return 0;
	}

	int count = 0;
	if (SQLFetch(statement) == SQL_SUCCESS)
	{
		const std::string count_string = ReadColumnString(statement, 1);
		if (!count_string.empty())
		{
			count = std::stoi(count_string);
		}
	}

	SQLFreeHandle(SQL_HANDLE_STMT, statement);
	return count;
}

std::string ClusterUploadStore::GetConnectionSummary() const
{
	const MySqlConnectionSettings settings = GetConnectionSettings();
	std::ostringstream stream;
	stream << settings.username << "@" << settings.host << ":" << settings.port << "/" << settings.database;
	return stream.str();
}

MySqlConnectionSettings ClusterUploadStore::GetConnectionSettings() const
{
	std::lock_guard<std::mutex> lock(mutex_);
	return connection_settings_;
}

std::string ClusterUploadStore::GetQualifiedTableName(const char* base_name) const
{
	const MySqlConnectionSettings settings = GetConnectionSettings();
	return settings.table_prefix + base_name;
}
} // namespace ExoItems
