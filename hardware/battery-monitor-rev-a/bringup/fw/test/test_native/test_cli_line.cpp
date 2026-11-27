// Host tests of the command-line input; run by main() in test_guard_logic.cpp.

#include <unity.h>

#include "../../src/cli_line.h"

using cli::Input;

// Result of the last character of `text`.
static Input feedAll(cli::LineReader &reader, const char *text)
{
    Input last = Input::NONE;
    for (; *text != '\0'; ++text) last = reader.feed(*text);
    return last;
}

static void test_stop_line_stops(void)
{
    cli::LineReader r;
    TEST_ASSERT_TRUE(feedAll(r, "stop\n") == Input::STOP);
    TEST_ASSERT_TRUE(feedAll(r, "STOP\r") == Input::STOP);
    TEST_ASSERT_TRUE(feedAll(r, "  stop now\n") == Input::STOP);
    TEST_ASSERT_TRUE(feedAll(r, "st") == Input::NONE); // the line may arrive in parts
    TEST_ASSERT_TRUE(feedAll(r, "op") == Input::NONE);
    TEST_ASSERT_TRUE(r.feed('\n') == Input::STOP);
}

static void test_ctrl_c_stops_at_once(void)
{
    cli::LineReader r;
    TEST_ASSERT_TRUE(feedAll(r, "loa\x03") == Input::STOP);
    TEST_ASSERT_TRUE(feedAll(r, "info\n") == Input::LINE); // the partial line is gone
    TEST_ASSERT_EQUAL_STRING("info", r.line());
}

static void test_other_lines_with_an_s_do_not_stop(void)
{
    cli::LineReader r;
    TEST_ASSERT_TRUE(feedAll(r, "ads_noise 100\n") == Input::LINE);
    TEST_ASSERT_EQUAL_STRING("ads_noise 100", r.line());
    TEST_ASSERT_TRUE(feedAll(r, "sto\n") == Input::LINE);
    TEST_ASSERT_TRUE(feedAll(r, "stopwatch\n") == Input::LINE);
    TEST_ASSERT_TRUE(feedAll(r, "led stop\n") == Input::LINE);
    TEST_ASSERT_TRUE(feedAll(r, "\r\n") == Input::NONE);
}

static void test_overlong_line_is_cut(void)
{
    cli::LineReader r;
    for (int i = 0; i < 500; ++i) TEST_ASSERT_TRUE(r.feed('x') == Input::NONE);
    TEST_ASSERT_TRUE(r.feed('\n') == Input::LINE);
    TEST_ASSERT_EQUAL_INT(191, static_cast<int>(strlen(r.line())));
}

void runCliLineTests(void)
{
    RUN_TEST(test_stop_line_stops);
    RUN_TEST(test_ctrl_c_stops_at_once);
    RUN_TEST(test_other_lines_with_an_s_do_not_stop);
    RUN_TEST(test_overlong_line_is_cut);
}
