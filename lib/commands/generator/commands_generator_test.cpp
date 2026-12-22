#include "lib/commands/generator/commands_generator.h"

#include <gtest/gtest.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

namespace {
    // written into the working directory of the test (its build directory)
    constexpr const char* INPUT_PATH = "commands_generator_test.json";
    constexpr const char* OUTPUT_PATH = "commands_generator_test.h";

    int generateFromMessages(const std::string& messages, std::string& output);
}

// The 'values' attribute of an integer field passes into the contract; invalid 'values' stop the generation.
TEST(CommandsGeneratorTest, FieldValues) {
    std::string output;
    printf("[CG] an integer field with values: generated, the values are in the contract\n");
    ASSERT_EQ(generateFromMessages(R"({"id":50100,"name":"T_MODE","routes":[],
        "fields":[{"name":"scenario","type":"uint8","optional":true,"values":["ramp","jump"]}]})", output), EXIT_SUCCESS);
    ASSERT_NE(output.find(R"(\"values\":[\"ramp\",\"jump\"])"), std::string::npos) << output;

    printf("[CG] values of a string field: refused\n");
    ASSERT_EQ(generateFromMessages(R"({"id":50100,"name":"T_MODE","routes":[],
        "fields":[{"name":"scenario","type":"char8byte","values":["ramp"]}]})", output), EXIT_FAILURE);

    printf("[CG] empty values: refused\n");
    ASSERT_EQ(generateFromMessages(R"({"id":50100,"name":"T_MODE","routes":[],
        "fields":[{"name":"scenario","type":"uint8","values":[]}]})", output), EXIT_FAILURE);

    printf("[CG] an empty value label: refused\n");
    ASSERT_EQ(generateFromMessages(R"({"id":50100,"name":"T_MODE","routes":[],
        "fields":[{"name":"scenario","type":"uint8","values":["ramp",""]}]})", output), EXIT_FAILURE);
}

namespace {
    int generateFromMessages(const std::string& messages, std::string& output) {
        output.clear();
        std::remove(OUTPUT_PATH);
        {
            std::ofstream input(INPUT_PATH, std::ios::trunc);
            input << R"({"base_index":50000,"messages":[)" << messages << "]}";
        }
        const commands_generator_options_t options{
            .sources = {{.path = INPUT_PATH, .namePrefix = "T_", .emitIds = true}},
            .routes = {},
            .outputPath = OUTPUT_PATH,
            .guard = "COMMANDS_GENERATOR_TEST_H",
            .includes = {},
            .baseIndexName = "",
            .symbolPrefix = "test",
        };
        const int result = generateCommandsHeader(options);
        std::ifstream generated(OUTPUT_PATH);
        std::ostringstream text;
        text << generated.rdbuf();
        output = text.str();
        return result;
    }
}
