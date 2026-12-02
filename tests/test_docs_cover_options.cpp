#include <fstream>
#include <iterator>
#include <configuration/particles_playground_configuration.h>
#include <string>

// this include must be the last one
#include <catch2/catch_test_macros.hpp>

// PPG_DOCS_DIR is set by tests/CMakeLists.txt

TEST_CASE("every json key the solver reads is documented in the user manual")
{
    std::ifstream manual_file(std::string(PPG_DOCS_DIR) + "/user_manual.md");
    REQUIRE(manual_file.is_open());
    const std::string manual((std::istreambuf_iterator<char>(manual_file)),
                             std::istreambuf_iterator<char>());

    const auto keys = ParticlesPlaygroundConfiguration::option_keys();
    REQUIRE(!keys.empty());

    for (const std::string &key : keys)
    {
        INFO("json key not documented in docs/user_manual.md: " << key);
        // Keys are documented in code format, e.g. `center`
        CHECK(manual.find("`" + key + "`") != std::string::npos);
    }
}
