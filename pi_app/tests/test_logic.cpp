/* test_logic: 생성 코드 · 후처리를 MIL 테스트와 같은 기대값으로 확인 (NCNN, libcamera, Pi 없이)
 *   cases/unit_decide/, cases/unit_can_sender/의 csv       tests/<모델>.xlsx의 MIL 케이스 (export_cases.m)
 *   cases/postprocess.csv                                  Postprocess 블록 코드의 결과 (export_cases.m)
 * 사용법: test_logic [cases 폴더]   (기본: 빌드할 때의 pi_app/tests/cases)
 * 오차 0으로 비교 (MIL 테스트의 AbsTol 0과 같음). 하나라도 다르면 종료 코드 1 */
#include "logic.h"
#include "postprocess.h"
#include "sign_detector_params.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#ifndef TEST_CASES_DIR
#define TEST_CASES_DIR "cases"
#endif

namespace fs = std::filesystem;

namespace {

int g_fail = 0;

struct Table {
    std::vector<std::string> names;
    std::vector<std::vector<double>> rows;
};

std::vector<std::string> split(const std::string &line)
{
    std::vector<std::string> out;
    std::stringstream ss(line);
    std::string item;
    while (std::getline(ss, item, ',')) {
        out.push_back(item);
    }
    return out;
}

/* "# ..." 줄은 건너뜀. 첫 줄 = 열 이름, 나머지 = 숫자 (빈 칸 · NaN = 확인 안 함) */
Table read_table(const fs::path &file)
{
    Table t;
    std::ifstream in(file);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty() || line[0] == '#') {
            continue;
        }
        const std::vector<std::string> cells = split(line);
        if (t.names.empty()) {
            t.names = cells;
            continue;
        }
        std::vector<double> row;
        for (const std::string &c : cells) {
            row.push_back(c.empty() ? NAN : std::strtod(c.c_str(), nullptr));
        }
        row.resize(t.names.size(), NAN);
        t.rows.push_back(row);
    }
    return t;
}

std::vector<fs::path> csv_files(const fs::path &dir)
{
    std::vector<fs::path> files;
    if (fs::is_directory(dir)) {
        for (const fs::directory_entry &e : fs::directory_iterator(dir)) {
            if (e.path().extension() == ".csv") {
                files.push_back(e.path());
            }
        }
    }
    std::sort(files.begin(), files.end());
    return files;
}

using Outputs = std::vector<std::pair<std::string, double>>;   /* 출력 이름 → 값 */

/* 한 케이스: 행마다 step을 부르고, 시트에 있는 출력 열만 이름으로 찾아 비교. 첫 불일치만 보고
 * 앞의 n_in열 = 입력 (모델 입력 순서), 그 뒤 = 출력 (시트마다 확인하는 출력이 다름) */
template <typename Step>
void run_case(const fs::path &file, size_t n_in, Step step)
{
    const Table t = read_table(file);
    logic_initialize();
    std::string detail;
    for (size_t j = n_in; j < t.names.size() && detail.empty(); j++) {
        bool known = false;
        for (const auto &o : step(std::vector<double>(n_in, 0.0).data(), true)) {
            known = known || o.first == t.names[j];
        }
        if (!known) {
            detail = "unknown output column " + t.names[j];
        }
    }
    for (size_t r = 0; r < t.rows.size() && detail.empty(); r++) {
        const std::vector<double> &row = t.rows[r];
        const Outputs got = step(row.data(), false);
        for (size_t j = n_in; j < t.names.size() && detail.empty(); j++) {
            for (const auto &o : got) {
                if (o.first == t.names[j] && !std::isnan(row[j]) && o.second != row[j]) {
                    char buf[160];
                    (void)snprintf(buf, sizeof(buf), "row %zu %s: got %.17g want %.17g", r + 1, t.names[j].c_str(),
                                   o.second, row[j]);
                    detail = buf;
                }
            }
        }
    }
    const bool ok = detail.empty() && !t.rows.empty();
    if (!ok) {
        g_fail++;
    }
    (void)printf("%s %-45s %3zu rows %s\n", ok ? "PASS" : "FAIL", file.stem().string().c_str(), t.rows.size(),
                 t.rows.empty() ? "(no rows)" : detail.c_str());
}

int test_decide(const fs::path &dir)
{
    const std::vector<fs::path> files = csv_files(dir);
    for (const fs::path &f : files) {
        run_case(f, 2, [](const double *in, bool names_only) {
            double limit = 0.0, detected = 0.0;
            if (!names_only) {
                decide_step(in[0], in[1], &limit, &detected);
            }
            return Outputs{{"speed_limit", limit}, {"detected", detected}};
        });
    }
    return static_cast<int>(files.size());
}

int test_can_sender(const fs::path &dir)
{
    const std::vector<fs::path> files = csv_files(dir);
    for (const fs::path &f : files) {
        run_case(f, 5, [](const double *in, bool names_only) {
            uint8_t d[4] = {0, 0, 0, 0};
            bool send = false;
            if (!names_only) {
                send = can_sender_step(in[0], in[1], in[2], in[3], in[4], d);
            }
            return Outputs{{"send", send ? 1.0 : 0.0},
                           {"data[1]", double(d[0])},
                           {"data[2]", double(d[1])},
                           {"data[3]", double(d[2])},
                           {"data[4]", double(d[3])}};
        });
    }
    return static_cast<int>(files.size());
}

/* postprocess.csv: 줄마다 기대 cls, y(8 x N) 행 순서 */
int test_postprocess(const fs::path &file)
{
    std::ifstream in(file);
    if (!in) {
        return 0;
    }
    std::string line;
    int n = 0, bad = 0;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') {
            continue;
        }
        const std::vector<std::string> cells = split(line);
        const int want = std::atoi(cells[0].c_str());
        std::vector<float> y;
        for (size_t i = 1; i < cells.size(); i++) {
            y.push_back(std::strtof(cells[i].c_str(), nullptr));
        }
        const int anchors = static_cast<int>(y.size() / 8);
        const int got = postprocess(y.data(), anchors, anchors, CONF_THRES, EDGE_PAD, 640, 480);
        n++;
        if (got != want) {
            if (bad == 0) {
                (void)printf("     postprocess case %d: got %d want %d\n", n, got, want);
            }
            bad++;
        }
    }
    if (bad > 0 || n == 0) {
        g_fail++;
    }
    (void)printf("%s %-45s %3d cases %s\n", bad == 0 && n > 0 ? "PASS" : "FAIL", "postprocess (Postprocess 블록과 대조)",
                 n, bad ? (std::to_string(bad) + " mismatched").c_str() : "");
    return n > 0 ? 1 : 0;
}

}  // namespace

int main(int argc, char **argv)
{
    const fs::path dir = argc > 1 ? fs::path(argv[1]) : fs::path(TEST_CASES_DIR);
    int count = 0;
    count += test_decide(dir / "unit_decide");
    count += test_can_sender(dir / "unit_can_sender");
    count += test_postprocess(dir / "postprocess.csv");
    if (count == 0) {
        (void)printf("no cases in %s (MATLAB에서 pi_app/tests/export_cases.m 실행)\n", dir.string().c_str());
        return 1;
    }
    (void)printf("%d checks, %d failed\n", count, g_fail);
    return g_fail == 0 ? 0 : 1;
}
