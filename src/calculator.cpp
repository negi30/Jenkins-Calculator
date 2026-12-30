#include "calculator.hpp"

#include <array>
#include <charconv>
#include <cmath>
#include <system_error>

namespace calc {
namespace {

// Recursive descent parser: one function per precedence level, lowest first.
//   expression = term  { ("+" | "-") term }
//   term       = unary { ("*" | "/" | "%") unary }
//   unary      = ("+" | "-") unary | power
//   power      = primary [ "^" unary ]          so -2^2 = -4 and 2^3^2 = 2^9
//   primary    = number | "(" expression ")"
//
// It only views the caller's text and allocates nothing on the heap.
class Parser {
public:
    explicit Parser(std::string_view text) : text_(text) {}

    double parse() {
        const double value = expression();
        skip_spaces();
        if (pos_ != text_.size()) {
            throw CalcError("unexpected character", pos_);
        }
        return value;
    }

private:
    // Counts nesting and always uncounts it, even when an exception is thrown.
    class DepthGuard {
    public:
        DepthGuard(int& depth, std::size_t position) : depth_(depth) {
            if (depth_ >= kMaxDepth) {
                throw CalcError("expression is nested too deeply", position);
            }
            ++depth_;
        }
        ~DepthGuard() { --depth_; }
        DepthGuard(const DepthGuard&) = delete;
        DepthGuard& operator=(const DepthGuard&) = delete;

    private:
        int& depth_;
    };

    static double finite(double value, std::size_t position) {
        if (std::isnan(value)) {
            throw CalcError("result is not a real number", position);
        }
        if (std::isinf(value)) {
            throw CalcError("result is too large", position);
        }
        return value;
    }

    void skip_spaces() {
        while (pos_ < text_.size() &&
               (text_[pos_] == ' ' || text_[pos_] == '\t' ||
                text_[pos_] == '\r' || text_[pos_] == '\n')) {
            ++pos_;
        }
    }

    // Next meaningful character, or '\0' at the end.
    char peek() {
        skip_spaces();
        return pos_ < text_.size() ? text_[pos_] : '\0';
    }

    double expression() {
        double left = term();
        for (char op = peek(); op == '+' || op == '-'; op = peek()) {
            const std::size_t at = pos_++;
            const double right = term();
            left = finite(op == '+' ? left + right : left - right, at);
        }
        return left;
    }

    double term() {
        double left = unary();
        for (char op = peek(); op == '*' || op == '/' || op == '%'; op = peek()) {
            const std::size_t at = pos_++;
            const double right = unary();
            if (op != '*' && right == 0.0) {
                throw CalcError("cannot divide by zero", at);
            }
            if (op == '*') {
                left = finite(left * right, at);
            } else if (op == '/') {
                left = finite(left / right, at);
            } else {
                left = finite(std::fmod(left, right), at);
            }
        }
        return left;
    }

    // Every recursive path goes through here, so this one guard bounds them all.
    double unary() {
        const char sign = peek();
        const DepthGuard guard(depth_, pos_);
        if (sign == '+' || sign == '-') {
            ++pos_;
            const double value = unary();
            return sign == '-' ? -value : value;
        }
        return power();
    }

    double power() {
        const double base = primary();
        if (peek() != '^') {
            return base;
        }
        const std::size_t at = pos_++;
        const double exponent = unary();
        if (base == 0.0 && exponent < 0.0) {
            throw CalcError("cannot divide by zero", at);
        }
        return finite(std::pow(base, exponent), at);
    }

    double primary() {
        const char next = peek();
        if (next == '(') {
            const std::size_t open = pos_++;
            const double value = expression();
            if (peek() != ')') {
                throw CalcError("bracket is never closed", open);
            }
            ++pos_;
            return value;
        }
        if ((next >= '0' && next <= '9') || next == '.') {
            return number();
        }
        throw CalcError("expected a number or an opening bracket", pos_);
    }

    double number() {
        const std::size_t start = pos_;
        const char* const first = text_.data() + start;
        const char* const last = text_.data() + text_.size();
        double value = 0.0;
        const auto [end, error] = std::from_chars(first, last, value);
        if (error == std::errc::result_out_of_range) {
            throw CalcError("number is out of range", start);
        }
        if (error != std::errc{}) {
            throw CalcError("invalid number", start);
        }
        pos_ += static_cast<std::size_t>(end - first);
        return value;
    }

    std::string_view text_;
    std::size_t pos_ = 0;
    int depth_ = 0;
};

}  // namespace

double evaluate(std::string_view expression) {
    if (expression.size() > kMaxExpressionLength) {
        throw CalcError("expression is too long", kMaxExpressionLength);
    }
    return Parser(expression).parse();
}

std::string format_number(double value) {
    if (value == 0.0) {
        return "0";  // also turns -0 into 0
    }
    // Write everyday sizes out in full, and use 1e+20 style for the extremes.
    const double size = std::fabs(value);
    const auto format = size >= 1e-6 && size < 1e15 ? std::chars_format::fixed
                                                     : std::chars_format::scientific;
    std::array<char, 64> buffer{};
    const auto [end, error] =
        std::to_chars(buffer.data(), buffer.data() + buffer.size(), value, format);
    if (error != std::errc{}) {
        throw std::runtime_error("could not format number");
    }
    return {buffer.data(), end};
}

}  // namespace calc
