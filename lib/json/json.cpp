#include "../filelib.h"

#include "json.h"

#include <filesystem>
#include <cstdlib>
#include <memory>
#include <string_view>
#include <unistd.h>

JlistResult jlistNext(FILE* stream, Json::Value& value, bool header) {
    char* buffer = nullptr;
    size_t capacity = 0;
    auto length = getline(&buffer, &capacity, stream);
    std::unique_ptr<char, decltype(&free)> storage(buffer, free);
    if (ferror(stream)) { return JlistResult::error; }
    if (length < 0) { return feof(stream) ? JlistResult::end : JlistResult::error; }
    const std::string prefix = header ? J_HEADER_KEY + J_KEY_DELIMITER : "";
    Json::CharReaderBuilder builder;
    Json::CharReaderBuilder::strictMode(&builder.settings_);
    builder["strictRoot"] = false;
    std::unique_ptr<Json::CharReader> reader(builder.newCharReader());
    if (buffer[length - 1] == '\n' && std::string_view(buffer, length).substr(0, prefix.size()) == prefix &&
        reader->parse(buffer + prefix.size(), buffer + length, &value, nullptr)) {
        return JlistResult::record;
    }
    return fgetc(stream) == EOF && feof(stream) && !ferror(stream) ? JlistResult::brokenTail : JlistResult::error;
}

bool jlistAppend(FILE* stream, const Json::Value& value, bool header) {
    Json::FastWriter writer;
    std::string line = (header ? J_HEADER_KEY + J_KEY_DELIMITER : "") + writer.write(value);
    return fwrite(line.data(), 1, line.size(), stream) == line.size();
}

long jlistPosition(FILE* stream) {
    return ftell(stream);
}

bool jlistTruncate(FILE* stream, long offset) {
    return offset >= 0 && fseek(stream, 0, SEEK_END) == 0 && ftell(stream) >= offset &&
        fseek(stream, offset, SEEK_SET) == 0 && ftruncate(fileno(stream), offset) == 0;
}

bool jlistFlush(FILE* stream) {
    return fflush(stream) == 0 && !ferror(stream);
}

const std::string ON_JLIST_WRITE = "[jlistWrite()]";

bool jlistWrite(const std::string& filepath, const Json::Value& jv, bool addNewLine) {
    Json::FastWriter writer;

    FILE *fptr = fopen(filepath.c_str(), "a");
    if (fptr == nullptr) {
        printf("%s ERROR: can't open %s for appending", ON_JLIST_WRITE.c_str(), filepath.c_str());
        return false;
    }

    int cnt = fprintf(fptr, "%s%s", (addNewLine ? "\n" : ""), writer.write(jv).c_str());
    fclose(fptr);

    return cnt > 0 ;
}

const std::string ON_JLIST_WRITE_ALL = "[jlistWriteAll()]";

bool jlistWriteAll(const std::string& filepath, const Json::Value& jvHeader, const Json::Value& jvList) {
    Json::FastWriter writer;

    FILE *fptr = fopen(filepath.c_str(), "w");
    if (fptr == nullptr) {
        printf("%s ERROR: can't open %s for writing", ON_JLIST_WRITE_ALL.c_str(), filepath.c_str());
        return false;
    }

    if (!jvHeader.empty()) {
        auto headerStr = writer.write(jvHeader);
        if (!headerStr.empty() && fprintf(fptr, "%s",  (J_HEADER_KEY + J_KEY_DELIMITER + headerStr).c_str()) < 1) {
            return false;
        }
    }

    for (int i = 0; i < jvList.size(); i++) {
        if (fprintf(fptr, "%s", writer.write(jvList[i]).c_str()) < 1) {
            return false;
        }
    }
    fclose(fptr);

    return true;
}


const std::string ON_JLIST_READ_ALL = "[jlistReadAll()]";
bool jlistReadAll(const std::string& filepath, Json::Value& jvHeader, Json::Value& jvList, bool ignoreErrors) {
    if (!std::filesystem::exists(filepath)) {
        return false;
    }

    Json::Reader reader;
    jvHeader.clear();
    jvList.clear();

    bool headerOk = false;

    std::vector<std::string> lines;
    if (!readFileByLines(filepath, lines)) {
        return false;
    }

    for (int i = 0; i < lines.size(); i++) {
        auto& line = lines[i];
        auto pos = line.find(J_KEY_DELIMITER);
        if (pos == J_HEADER_KEY.length() && line.substr(0, pos) == J_HEADER_KEY) {
            if (headerOk) {
                printf("%s ERROR: header line duplicate is omitted / %s", ON_JLIST_READ_ALL.c_str(), line.c_str());
            } else if (reader.parse(line.substr(pos + J_KEY_DELIMITER.length()), jvHeader)) {
                headerOk = true;
            } else {
                printf("%s ERROR: header line is wrong / %s", ON_JLIST_READ_ALL.c_str(), line.c_str());
                if (!ignoreErrors) {
                    return false;
                }
            }
        } else {
            Json::Value jv;
            if (reader.parse(line, jv)) {
                jvList.append(jv);
                // printf("parsed: %s --> jv_list.size(): %d\n", line.c_str(), jv_list.size());

            } else if (!line.empty()) {
                printf("%s ERROR: can't parse jlist line #%d (of %lu total lines): '%s'\n\n", ON_JLIST_READ_ALL.c_str(), i, lines.size(), line.c_str());
                if (!ignoreErrors) {
                    return false;
                }

            }
        }
    }

    return true;
}


const std::string ON_JSON_READ = "[jsonRead()]";
bool jsonRead(const std::string& filepath, Json::Value& jv) {
    if (!std::filesystem::exists(filepath)) {
        return false;
    }

    Json::Reader reader;
    jv.clear();

    std::string json; readFile(filepath,json);
    if (reader.parse(json, jv)) {
        return true;
    }

    printf("%s ERROR: can't read json (%s) from %s\n", ON_JSON_READ.c_str(), json.c_str(), filepath.c_str());
    return false;
}

const std::string ON_JSON_WRITE = "[jsonWrite()]";
bool jsonWrite(const std::string& filepath, const Json::Value& jv) {
    Json::FastWriter writer;
    auto jsonStr = writer.write(jv);
    FILE *fptr = fopen(filepath.c_str(), "w");
    if (fptr == nullptr) {
        printf("%s ERROR: can't create file: %s\n", ON_JSON_WRITE.c_str(), filepath.c_str());
        return false;
    }

    if (fprintf(fptr, "%s", jsonStr.c_str()) < 1) {
        printf("%s ERROR: can't write (%s) into file: %s\n", ON_JSON_WRITE.c_str(), jsonStr.c_str(), filepath.c_str());
        fclose(fptr);
        return false;
    }
    fclose(fptr);

    return true;
}




// bool jdictReadKV(const std::string& filepath, const std::string& key, Json::Value& jv) {
//     if (!std::filesystem::exists(filepath)) {
//         return false;
//     }
//
//     Json::Reader reader;
//     jv.clear();
//
//     std::vector<std::string> lines;
//     readFileByLines(filepath, lines);
//
//     for (const auto& line : lines) {
//         auto pos = line.find(J_KEY_DELIMITER);
//         if (pos == key.length() && line.substr(0, pos) == key) {
//             if (reader.parse(line.substr(pos + J_KEY_DELIMITER.length()), jv)) {
//                 return true;
//             }
//             printf(("jdictReadKV() for key '%s' in %s: " + reader.getFormattedErrorMessages()).c_str(), key.c_str(), filepath.c_str());
//         }
//     }
//
//     printf("jdictReadKV(): no data for key '%s' in %s\n", key.c_str(), filepath.c_str());
//     return false;
// }
//
