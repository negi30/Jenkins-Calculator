#include "server.hpp"

#include <string>
#include <thread>

#include <gtest/gtest.h>

// Starts the real server on a free port and talks to it over HTTP.
class ServerTest : public testing::Test {
protected:
    void SetUp() override {
        app_.attach(server_);
        port_ = server_.bind_to_any_port("127.0.0.1");
        ASSERT_GT(port_, 0);
        thread_ = std::thread([this] { server_.listen_after_bind(); });
        server_.wait_until_ready();
    }
    void TearDown() override {
        server_.stop();
        if (thread_.joinable()) {
            thread_.join();
        }
    }
    [[nodiscard]] httplib::Client client() const {
        return httplib::Client("127.0.0.1", port_);
    }

private:
    calc::App app_{calc::Config{.port = 0, .cache_bytes = 100'000, .version = "test-1"}};
    httplib::Server server_;
    std::thread thread_;
    int port_ = 0;
};

TEST_F(ServerTest, ServesPageHealthAndVersion) {
    auto http = client();
    const auto page = http.Get("/");
    ASSERT_TRUE(page);
    EXPECT_EQ(page->status, 200);
    EXPECT_NE(page->body.find("rel=\"icon\""), std::string::npos);
    const auto health = http.Get("/health");
    ASSERT_TRUE(health);
    EXPECT_EQ(health->body, "ok");
    const auto version = http.Get("/version");
    ASSERT_TRUE(version);
    EXPECT_EQ(version->body, R"({"version":"test-1"})");
}

TEST_F(ServerTest, CalculatesByPostAndGet) {
    auto http = client();
    const auto post = http.Post("/calculate", "(2+3)*4", "text/plain");
    ASSERT_TRUE(post);
    EXPECT_EQ(post->status, 200);
    EXPECT_EQ(post->body, R"({"result":20})");
    const auto get = http.Get("/calculate?expr=2%2B3");
    ASSERT_TRUE(get);
    EXPECT_EQ(get->body, R"({"result":5})");
}

TEST_F(ServerTest, ExplainsBadRequests) {
    auto http = client();
    const auto divide = http.Post("/calculate", "1/0", "text/plain");
    ASSERT_TRUE(divide);
    EXPECT_EQ(divide->status, 400);
    EXPECT_EQ(divide->body, R"({"error":"cannot divide by zero","position":1})");
    const auto missing = http.Get("/calculate");
    ASSERT_TRUE(missing);
    EXPECT_EQ(missing->status, 400);
    const auto unknown = http.Get("/nope");
    ASSERT_TRUE(unknown);
    EXPECT_EQ(unknown->status, 404);
}

TEST_F(ServerTest, RejectsOversizedBody) {
    auto http = client();
    const auto reply = http.Post("/calculate", std::string(5000, '1'), "text/plain");
    ASSERT_TRUE(reply);
    EXPECT_EQ(reply->status, 413);
}

TEST_F(ServerTest, RepeatedExpressionUsesCache) {
    auto http = client();
    ASSERT_TRUE(http.Post("/calculate", "6*7", "text/plain"));
    ASSERT_TRUE(http.Post("/calculate", "6*7", "text/plain"));
    const auto stats = http.Get("/stats");
    ASSERT_TRUE(stats);
    EXPECT_NE(stats->body.find("\"hits\":1"), std::string::npos) << stats->body;
}
