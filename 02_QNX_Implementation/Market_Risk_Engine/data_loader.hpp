#ifndef DATA_LOADER_HPP
#define DATA_LOADER_HPP

#include <string>
#include <vector>

struct DatabaseInfo
{
    std::string database_path;
    std::vector<std::string> tables;
};

struct CsvTable
{
    std::string name;
    std::vector<std::string> headers;
    std::vector<std::vector<std::string>> rows;

    int column_index(const std::string& column_name) const;
};

class DataLoader
{
public:
    explicit DataLoader(const std::string& data_dir);
    ~DataLoader() = default;

    DataLoader(const DataLoader&) = delete;
    DataLoader& operator=(const DataLoader&) = delete;

    bool connect();
    bool load_table_names();
    bool is_connected() const;
    void close();

    bool has_table(const std::string& table_name) const;
    bool validate_required_tables(std::vector<std::string>& missing_tables) const;
    bool load_csv_table(const std::string& table_name, CsvTable& out_table) const;

    const DatabaseInfo& get_info() const;

    static const std::vector<std::string>& required_tables();
    static const std::vector<std::string>& optional_tables();

private:
    std::string table_path(const std::string& table_name) const;

    DatabaseInfo info;
    bool connected = false;
};

#endif