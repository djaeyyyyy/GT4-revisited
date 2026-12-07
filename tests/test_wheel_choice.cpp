// Developer tools' Car wheel texture choice file (settings/wheel_choice.h): what is read from it and what is written.

#include "test_framework.h"

#include "gt4r/settings/wheel_choice.h"

using namespace gt4r;

TEST(wheel_choice_file_reads_labels) {
    // Comments, names after '#', blank lines, any case, a car twice: each label once, in order.
    const std::vector<std::string> l = settings::parse_wheel_choice("# a comment\n\nKA_01   # Some car\r\nho_02\nka_01\n  mi_03  \n");
    CHECK((l == std::vector<std::string>{"ho_02", "ka_01", "mi_03"}));
    CHECK(settings::parse_wheel_choice("").empty());
}

TEST(wheel_choice_file_round_trip) {
    const std::vector<std::string> l{"ho_02", "ka_01"};
    const std::string t = settings::wheel_choice_text(l, [](const std::string& s) { return s == "ka_01" ? std::string("A car") : std::string(); });
    CHECK(t.find("ka_01") != std::string::npos && t.find("# A car") != std::string::npos);
    CHECK(settings::parse_wheel_choice(t) == l);
}
