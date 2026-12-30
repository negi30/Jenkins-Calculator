#pragma once

#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>

namespace calc {

// Limits that keep one request from using too much stack or CPU.
inline constexpr std::size_t kMaxExpressionLength = 256;
inline constexpr int kMaxDepth = 64;

// A problem with the user's expression. position is a 0-based character index.
class CalcError : public std::runtime_error {
public:
    CalcError(const char* message, std::size_t position)
        : std::runtime_error(message), position_(position) {}
    [[nodiscard]] std::size_t position() const noexcept { return position_; }

private:
    std::size_t position_;
};

// Supports + - * / % ^, brackets, unary signs, decimals and 1e3 notation.
// Throws CalcError if the expression is invalid or has no finite result.
[[nodiscard]] double evaluate(std::string_view expression);

// Shortest text that reads back as the same number: 5.0 -> "5".
[[nodiscard]] std::string format_number(double value);

}  // namespace calc
