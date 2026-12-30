#include "calculator.hpp"

#include <ostream>
#include <string>

#include <gtest/gtest.h>

using calc::CalcError;
using calc::evaluate;
using calc::format_number;

struct Case {
    const char* expression;
    double expected;
};

// Makes test names show the expression instead of raw bytes.
void PrintTo(const Case& c, std::ostream* out) { *out << c.expression; }

class ValidExpression : public testing::TestWithParam<Case> {};

TEST_P(ValidExpression, HasExpectedResult) {
    EXPECT_DOUBLE_EQ(evaluate(GetParam().expression), GetParam().expected);
}

INSTANTIATE_TEST_SUITE_P(
    Calculator, ValidExpression,
    testing::Values(Case{"2+3", 5}, Case{"5-3", 2}, Case{"4*3", 12}, Case{"10/4", 2.5},
                    Case{"7%4", 3}, Case{"2+3*4", 14}, Case{"(2+3)*4", 20},
                    Case{"10-3-2", 5}, Case{"2^3^2", 512}, Case{"-2^2", -4},
                    Case{"2^-1", 0.5}, Case{"--3", 3}, Case{"2*-3", -6},
                    Case{" 1 + 1 ", 2}, Case{".5+1e3", 1000.5}, Case{"((7))", 7}));

struct BadCase {
    const char* expression;
    const char* message;
    std::size_t position;
};

void PrintTo(const BadCase& c, std::ostream* out) { *out << '"' << c.expression << '"'; }

class InvalidExpression : public testing::TestWithParam<BadCase> {};

TEST_P(InvalidExpression, ReportsMessageAndPosition) {
    try {
        (void)evaluate(GetParam().expression);
        FAIL() << "expected an error";
    } catch (const CalcError& error) {
        EXPECT_STREQ(error.what(), GetParam().message);
        EXPECT_EQ(error.position(), GetParam().position);
    }
}

INSTANTIATE_TEST_SUITE_P(
    Calculator, InvalidExpression,
    testing::Values(BadCase{"", "expected a number or an opening bracket", 0},
                    BadCase{"2+", "expected a number or an opening bracket", 2},
                    BadCase{"nan", "expected a number or an opening bracket", 0},
                    BadCase{"2 3", "unexpected character", 2},
                    BadCase{"2)", "unexpected character", 1},
                    BadCase{"(2+3", "bracket is never closed", 0},
                    BadCase{"1/0", "cannot divide by zero", 1},
                    BadCase{"1%0", "cannot divide by zero", 1},
                    BadCase{"0^-1", "cannot divide by zero", 1},
                    BadCase{"1e308*10", "result is too large", 5},
                    BadCase{"(-8)^0.5", "result is not a real number", 4},
                    BadCase{"1e999", "number is out of range", 0}));

TEST(Calculator, LimitsLength) {
    EXPECT_NO_THROW((void)evaluate(std::string(calc::kMaxExpressionLength, '1')));
    EXPECT_THROW((void)evaluate(std::string(calc::kMaxExpressionLength + 1, '1')), CalcError);
}

TEST(Calculator, LimitsNesting) {
    const auto nested = [](int depth) {
        const auto n = static_cast<std::size_t>(depth);
        return std::string(n, '(') + "1" + std::string(n, ')');
    };
    EXPECT_DOUBLE_EQ(evaluate(nested(calc::kMaxDepth - 1)), 1);
    EXPECT_THROW((void)evaluate(nested(calc::kMaxDepth)), CalcError);
    EXPECT_THROW((void)evaluate(std::string(200, '-') + "1"), CalcError);
}

TEST(FormatNumber, IsShortAndExact) {
    EXPECT_EQ(format_number(5.0), "5");
    EXPECT_EQ(format_number(2.5), "2.5");
    EXPECT_EQ(format_number(-0.0), "0");
    EXPECT_EQ(format_number(100000.0), "100000");
    EXPECT_EQ(format_number(1e20), "1e+20");
    EXPECT_EQ(format_number(0.1 + 0.2), "0.30000000000000004");
}
