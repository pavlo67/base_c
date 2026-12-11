#include "odslib.h"

#include <cstdio>

#include <zip.h>

static std::string odsContentXml(const ods_table_t& table);
static std::string odsCellXml(const ods_cell_t& cell);
static std::string odsColumnName(size_t columnN);
static std::string odsXmlEscape(const std::string& text);
static bool        odsAddZipEntry(zip_t* archive, const char* name, const std::string& content, bool store);

const char* ODS_MIMETYPE = "application/vnd.oasis.opendocument.spreadsheet";
const char* ODS_MANIFEST_XML =
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
    "<manifest:manifest xmlns:manifest=\"urn:oasis:names:tc:opendocument:xmlns:manifest:1.0\" manifest:version=\"1.2\">\n"
    " <manifest:file-entry manifest:full-path=\"/\" manifest:version=\"1.2\" "
    "manifest:media-type=\"application/vnd.oasis.opendocument.spreadsheet\"/>\n"
    " <manifest:file-entry manifest:full-path=\"content.xml\" manifest:media-type=\"text/xml\"/>\n"
    "</manifest:manifest>\n";

const char* ON_WRITE_ODS_TABLE = "[writeOdsTable()] ERROR:";

bool writeOdsTable(const std::filesystem::path& path, const ods_table_t& table) {
    if (table.header.empty()) {
        printf("%s header is empty for %s\n", ON_WRITE_ODS_TABLE, path.c_str());
        return false;
    }
    const std::string content = odsContentXml(table);
    const std::string mimetype = ODS_MIMETYPE;
    const std::string manifest = ODS_MANIFEST_XML;

    int error = 0;
    zip_t* archive = zip_open(path.c_str(), ZIP_CREATE | ZIP_TRUNCATE, &error);
    if (!archive) {
        zip_error_t zipError;
        zip_error_init_with_code(&zipError, error);
        printf("%s cannot create %s: %s\n", ON_WRITE_ODS_TABLE, path.c_str(), zip_error_strerror(&zipError));
        zip_error_fini(&zipError);
        return false;
    }
    if (!odsAddZipEntry(archive, "mimetype", mimetype, true)
    || !odsAddZipEntry(archive, "META-INF/manifest.xml", manifest, false)
    || !odsAddZipEntry(archive, "content.xml", content, false)) {
        zip_discard(archive);
        return false;
    }
    if (zip_close(archive) != 0) {
        printf("%s cannot write %s: %s\n", ON_WRITE_ODS_TABLE, path.c_str(), zip_strerror(archive));
        zip_discard(archive);
        return false;
    }
    return true;
}

// helpers -------------------------------------------------------------------------------------------------------------

static std::string odsContentXml(const ods_table_t& table) {
    const size_t columnsCnt = table.header.size();
    std::string xml =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<office:document-content"
        " xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\""
        " xmlns:style=\"urn:oasis:names:tc:opendocument:xmlns:style:1.0\""
        " xmlns:text=\"urn:oasis:names:tc:opendocument:xmlns:text:1.0\""
        " xmlns:table=\"urn:oasis:names:tc:opendocument:xmlns:table:1.0\""
        " xmlns:number=\"urn:oasis:names:tc:opendocument:xmlns:datastyle:1.0\""
        " xmlns:fo=\"urn:oasis:names:tc:opendocument:xmlns:xsl-fo-compatible:1.0\""
        " office:version=\"1.2\">\n"
        "<office:automatic-styles>\n"
        " <number:number-style style:name=\"N2\"><number:number number:decimal-places=\"2\""
        " number:min-decimal-places=\"2\" number:min-integer-digits=\"1\"/></number:number-style>\n"
        " <number:percentage-style style:name=\"P2\"><number:number number:decimal-places=\"2\""
        " number:min-decimal-places=\"2\" number:min-integer-digits=\"1\"/><number:text>%</number:text>"
        "</number:percentage-style>\n"
        " <style:style style:name=\"co1\" style:family=\"table-column\">"
        "<style:table-column-properties style:column-width=\"3.2cm\"/></style:style>\n"
        " <style:style style:name=\"ceHead\" style:family=\"table-cell\">"
        "<style:table-cell-properties fo:wrap-option=\"wrap\" style:vertical-align=\"top\"/>"
        "<style:text-properties fo:font-weight=\"bold\"/></style:style>\n"
        " <style:style style:name=\"ceDec\" style:family=\"table-cell\" style:data-style-name=\"N2\"/>\n"
        " <style:style style:name=\"cePct\" style:family=\"table-cell\" style:data-style-name=\"P2\"/>\n"
        "</office:automatic-styles>\n"
        "<office:body><office:spreadsheet>\n";
    xml += "<table:table table:name=\"" + odsXmlEscape(table.name) + "\">\n";
    xml += "<table:table-column table:style-name=\"co1\" table:number-columns-repeated=\"" + std::to_string(columnsCnt) + "\"/>\n";
    xml += "<table:table-row>";
    for (const std::string& title : table.header) {
        xml += "<table:table-cell table:style-name=\"ceHead\" office:value-type=\"string\"><text:p>" + odsXmlEscape(title)
            + "</text:p></table:table-cell>";
    }
    xml += "</table:table-row>\n";
    for (size_t rowN = 0; rowN < table.rows.size(); ++rowN) {
        if (rowN % PROCESS_INFO_STEP == 0) {
            printf("#%zu/%zu at writing ods rows\n", rowN + 1, table.rows.size());
        }
        xml += "<table:table-row>";
        for (size_t columnN = 0; columnN < columnsCnt; ++columnN) {
            xml += columnN < table.rows[rowN].size() ? odsCellXml(table.rows[rowN][columnN]) : "<table:table-cell/>";
        }
        xml += "</table:table-row>\n";
    }
    xml += "</table:table>\n";
    if (table.autoFilter) {
        std::string quotedName;
        for (const char c : table.name) {
            quotedName += c == '\'' ? std::string("''") : std::string(1, c);
        }
        quotedName = "'" + quotedName + "'";
        const std::string address = quotedName + ".A1:" + quotedName + "." + odsColumnName(columnsCnt - 1)
            + std::to_string(table.rows.size() + 1);
        xml += "<table:database-ranges><table:database-range table:name=\"__Anonymous_Sheet_DB__0\""
               " table:target-range-address=\"" + odsXmlEscape(address) + "\" table:display-filter-buttons=\"true\"/>"
               "</table:database-ranges>\n";
    }
    xml += "</office:spreadsheet></office:body>\n</office:document-content>\n";
    return xml;
}

static std::string odsCellXml(const ods_cell_t& cell) {
    char value[64];
    switch (cell.kind) {
        case ods_cell_kind_t::TEXT:
            return "<table:table-cell office:value-type=\"string\"><text:p>" + odsXmlEscape(cell.text) + "</text:p></table:table-cell>";
        case ods_cell_kind_t::INTEGER:
            snprintf(value, sizeof(value), "%.0f", cell.number);
            return std::string("<table:table-cell office:value-type=\"float\" office:value=\"") + value + "\"><text:p>" + value
                + "</text:p></table:table-cell>";
        case ods_cell_kind_t::DECIMAL:
            snprintf(value, sizeof(value), "%.10g", cell.number);
            return std::string("<table:table-cell table:style-name=\"ceDec\" office:value-type=\"float\" office:value=\"")
                + value + "\"/>";
        case ods_cell_kind_t::PERCENT:
            snprintf(value, sizeof(value), "%.10g", cell.number);
            return std::string("<table:table-cell table:style-name=\"cePct\" office:value-type=\"percentage\" office:value=\"")
                + value + "\"/>";
        case ods_cell_kind_t::EMPTY:
            break;
    }
    return "<table:table-cell/>";
}

static std::string odsColumnName(size_t columnN) {
    std::string name;
    ++columnN;
    while (columnN > 0) {
        --columnN;
        name.insert(name.begin(), static_cast<char>('A' + columnN % 26));
        columnN /= 26;
    }
    return name;
}

static std::string odsXmlEscape(const std::string& text) {
    std::string escaped;
    escaped.reserve(text.size());
    for (const char c : text) {
        switch (c) {
            case '&':  escaped += "&amp;";  break;
            case '<':  escaped += "&lt;";   break;
            case '>':  escaped += "&gt;";   break;
            case '"':  escaped += "&quot;"; break;
            case '\'': escaped += "&apos;"; break;
            default:   escaped += c;        break;
        }
    }
    return escaped;
}

static bool odsAddZipEntry(zip_t* archive, const char* name, const std::string& content, bool store) {
    zip_source_t* source = zip_source_buffer(archive, content.data(), content.size(), 0);
    if (!source) {
        printf("[odsAddZipEntry()] ERROR: cannot create source for %s: %s\n", name, zip_strerror(archive));
        return false;
    }
    const zip_int64_t index = zip_file_add(archive, name, source, ZIP_FL_OVERWRITE | ZIP_FL_ENC_UTF_8);
    if (index < 0) {
        printf("[odsAddZipEntry()] ERROR: cannot add %s: %s\n", name, zip_strerror(archive));
        zip_source_free(source);
        return false;
    }
    if (store && zip_set_file_compression(archive, static_cast<zip_uint64_t>(index), ZIP_CM_STORE, 0) != 0) {
        printf("[odsAddZipEntry()] ERROR: cannot store %s uncompressed: %s\n", name, zip_strerror(archive));
        return false;
    }
    return true;
}
