/*
    2026JUL13       (c) dbj@dbj.org

    Smoke test for corelib/dbj_defer.h, corelib/dbj_result.h,
    corelib/dbj_simple_log.h, corelib/dbj_macros.h and
    corelib/dbj_clintro.h -- confirms the five compose: a CLI intro
    banner, a factory method returning a DBJ_MAKERESULT-generated
    tagged union, logged with DBJ_SIMPLE_LOG, with defer used for the
    obligatory cleanup-on-scope-exit demonstration, and DBJ_LOOP used to
    drive the demonstration N times. The actual pass/fail checking is
    done by corelib/third_party/tau's TEST()/REQUIRE/CHECK macros.

    Build (GCC 15+ required, see dbj_required_compile_time.h):
        gcc -std=c23 -Wall -Wextra -Wswitch -Werror -I. -Ithird_party/tau -o corelib_smoke_test.exe corelib_smoke_test.c
*/

#include <dbj_required_compile_time.h>

#include <stdio.h>
#include <string.h>
#include <errno.h>

#include <dbj_defer.h>
#include <dbj_simple_log.h>
#include <dbj_macros.h>
#include <dbj_clintro.h>

#define DBJ_INIFILE_IMPLEMENTATION
#include <third_party/inifile/inifile.h>

// TAU owns main(); the banner/demo below runs first via a constructor
// function, the same pre-main mechanism TAU itself uses to register tests.
#include <tau/tau.h>
TAU_MAIN()

typedef struct {
    int  id;
    char name[64];
} Widget;

typedef struct {
    int  id;
    char name[64];
} Midget;

#define DBJ_MAKERESULT_IMPLEMENTATION
#include <dbj_result.h>

// -----------------------------------------------------------------------------
DBJ_MAKERESULT(Widget);
DBJ_MAKERESULT(Midget);

// -----------------------------------------------------------------------------
static WidgetResult make_widget(int id, const char name[static 1]) {
    if (id < 0)
        return Widget_make_err(__func__, "negative id");

    Widget w = {.id = id};
    snprintf(w.name, sizeof w.name, "%s", name);
    return Widget_make_ok(w);
}
// -----------------------------------------------------------------------------
static MidgetResult make_midget(int id, const char name[static 1]) {
    if (id < 0)
        return Midget_make_err(__func__, "negative id");

    Midget m = {.id = id};
    snprintf(m.name, sizeof m.name, "%s", name);
    return Midget_make_ok(m);
}

#define MAKE_RESULT(v_) _Generic((v_),  \
    Widget: Widget_make_ok,             \
    Midget: Midget_make_ok)(v_)
// -----------------------------------------------------------------------------
TEST(Widget, make_widget_ok) {
    WidgetResult r = make_widget(1, "gizmo");
    REQUIRE_EQ(r.tag, DBJ_RESULT_OK);
    CHECK_EQ(r.Widget_OK.my_value.id, 1);
    CHECK_STREQ(r.Widget_OK.my_value.name, "gizmo");
}

TEST(Widget, make_widget_err) {
    WidgetResult r = make_widget(-1, "bad");
    REQUIRE_EQ(r.tag, DBJ_RESULT_ERR);
    CHECK_STREQ(r.Widget_ERR.message, "negative id");
}

TEST(Midget, make_midget_ok) {
    MidgetResult r = make_midget(1, "gizmo-jr");
    REQUIRE_EQ(r.tag, DBJ_RESULT_OK);
    CHECK_EQ(r.Midget_OK.my_value.id, 1);
    CHECK_STREQ(r.Midget_OK.my_value.name, "gizmo-jr");
}

TEST(Midget, make_midget_err) {
    MidgetResult r = make_midget(-1, "bad-jr");
    REQUIRE_EQ(r.tag, DBJ_RESULT_ERR);
    CHECK_STREQ(r.Midget_ERR.message, "negative id");
}
// -----------------------------------------------------------------------------
static void show_widget_result(WidgetResult r) {
    switch (r.tag) {
        case DBJ_RESULT_OK:
            DBJ_SIMPLE_LOG("ok: id=%d name=%s", r.Widget_OK.my_value.id, r.Widget_OK.my_value.name);
            break;
        case DBJ_RESULT_ERR:
            DBJ_SIMPLE_LOG("err: location=%s message=%s", r.Widget_ERR.location, r.Widget_ERR.message);
            break;
    }
}

static void show_midget_result(MidgetResult r) {
    switch (r.tag) {
        case DBJ_RESULT_OK:
            DBJ_SIMPLE_LOG("ok: id=%d name=%s", r.Midget_OK.my_value.id, r.Midget_OK.my_value.name);
            break;
        case DBJ_RESULT_ERR:
            DBJ_SIMPLE_LOG("err: location=%s message=%s", r.Midget_ERR.location, r.Midget_ERR.message);
            break;
    }
}

#define SHOW_RESULT(x_) _Generic((x_),        \
    WidgetResult: show_widget_result,         \
    MidgetResult: show_midget_result)(x_)
// -----------------------------------------------------------------------------
static int run_demo(void) {

    defer {
        DBJ_SIMPLE_LOG("run_demo(): leaving scope");
    }

    SHOW_RESULT(make_widget(1, "gizmo"));
    SHOW_RESULT(make_midget(1, "gizmo-jr"));

    SHOW_RESULT(make_widget(-1, "bad"));
    SHOW_RESULT(make_midget(-1, "bad-jr"));

    SHOW_RESULT(MAKE_RESULT(((Widget){.id = 2, .name = "widget-two"})));
    SHOW_RESULT(MAKE_RESULT(((Midget){.id = 2, .name = "midget-two"})));

    SHOW_RESULT(Midget_make_err(__func__, "bad midget"));

    DBJ_LOOP(3) {
        SHOW_RESULT(make_widget((int)loop_counter, "looped-widget"));
    }

    return 0;
}

// -----------------------------------------------------------------------------
static int ini_semver_handler(void *user, const char section[static MAX_SECTION],
                               const char name[static MAX_NAME],
                               const char value[static DBJ_INIFILE_MAX_LINE]) {
    (void)section;
    if (strcmp(name, "corelib_smoke_test_semver") != 0)
        return 1;

    char *out = (char *)user;
    size_t len = strlen(value);
    if (len >= 2 && value[0] == '"' && value[len - 1] == '"')
        snprintf(out, 32, "%.*s", (int)(len - 2), value + 1);
    else
        snprintf(out, 32, "%s", value);
    return 1;
}

// corelib_smoke_test.ini sits next to this source file, so look for it both
// as the current directory (running from corelib/) and as a subdirectory
// (running from the repo root, where the build drops the binary).
static void read_semver(char out[static 32]) {
    snprintf(out, 32, "%s", "0.5.0");

    Inifile_result result = ini_parse("corelib_smoke_test.ini", ini_semver_handler, out);
    if (result.error_ == ENOENT)
        result = ini_parse("corelib/corelib_smoke_test.ini", ini_semver_handler, out);

    if (result.error_)
        DBJ_SIMPLE_ERR_LOG("could not open corelib_smoke_test.ini (errno %d), using default version %s", result.error_, out);
    else if (result.optional_line_no_)
        DBJ_SIMPLE_ERR_LOG("parse error at line %d in corelib_smoke_test.ini", result.optional_line_no_);
}

__attribute__((constructor))
static void smoke_test_banner(void) {
    char semver[32];
    read_semver(semver);

    dbj_clintro("corelib_smoke_test", semver);
    (void)run_demo();
}
