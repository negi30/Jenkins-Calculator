#include "config.hpp"

#include <cstdlib>
#include <stdexcept>

#include <gtest/gtest.h>

class ConfigTest : public testing::Test {
protected:
    void SetUp() override { clear(); }
    void TearDown() override { clear(); }

private:
    static void clear() {
        for (const char* name : {"PORT", "CACHE_BYTES", "APP_VERSION"}) {
            unsetenv(name);
        }
    }
};

TEST_F(ConfigTest, HasDefaults) {
    const calc::Config config = calc::load_config();
    EXPECT_EQ(config.port, 8080);
    EXPECT_EQ(config.version, "dev");
}

TEST_F(ConfigTest, ReadsEnvironment) {
    setenv("PORT", "9000", 1);
    setenv("CACHE_BYTES", "0", 1);
    setenv("APP_VERSION", "7-abc123", 1);
    const calc::Config config = calc::load_config();
    EXPECT_EQ(config.port, 9000);
    EXPECT_EQ(config.cache_bytes, 0U);
    EXPECT_EQ(config.version, "7-abc123");
}

TEST_F(ConfigTest, RejectsBadValues) {
    for (const char* port : {"", "0", "65536", "80x", "-1"}) {
        setenv("PORT", port, 1);
        EXPECT_THROW((void)calc::load_config(), std::invalid_argument) << port;
    }
    unsetenv("PORT");
    setenv("APP_VERSION", "a\"b", 1);
    EXPECT_THROW((void)calc::load_config(), std::invalid_argument);
}
