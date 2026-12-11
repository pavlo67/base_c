#ifndef BASE_LIB_ODSLIB_H
#define BASE_LIB_ODSLIB_H

#include <filesystem>
#include <string>
#include <vector>

enum class ods_cell_kind_t { EMPTY, TEXT, INTEGER, DECIMAL, PERCENT };

struct ods_cell_t {
    ods_cell_kind_t kind   = ods_cell_kind_t::EMPTY;
    double          number = 0.0;  // PERCENT: 0.25 is shown as 25.00%
    std::string     text;
};

struct ods_table_t {
    std::string                          name;
    std::vector<std::string>             header;
    std::vector<std::vector<ods_cell_t>> rows;
    bool                                 autoFilter = false;  // sort/filter buttons in the header row
};

bool writeOdsTable(const std::filesystem::path& path, const ods_table_t& table);

#endif // BASE_LIB_ODSLIB_H
