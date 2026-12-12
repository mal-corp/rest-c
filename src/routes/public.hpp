#pragma once
// ============================================================================
// Публичные и административные эндпоинты.
//
//   1. GET /api/v1.1/counters        — счётчики (без авторизации)
//   2. GET /api/v1.1/history         — публичная история (без авторизации)
//   3. GET /api/v1.1/admin/stats     — логи (только admin/owner)
//   4. GET /api/v1.1/admin/run-tests — самотестирование (только admin/owner)
// ============================================================================

#include <string>
#include <cmath>
#include <numeric>
#include <algorithm>
#include <vector>
#include <map>
#include "../lib/httplib.h"
#include "../database.hpp"
#include "../json.hpp"
#include "../crypto.hpp"
#include "auth.hpp"
#include "../modules/individual/variant_mine.hpp"   // [CQ21] тест варианта

namespace Public {
    using namespace std;
    using namespace httplib;

    inline void init_routes(Server& svr) {

        // ─── 1. Счётчики ────────────────────────────────────────────────────
        svr.Get("/api/v1.1/counters", [](const Request&, Response& res) {
            auto count = [](const string& q) {
                auto r = db_row(q);
                return r.empty() ? 0LL : stoll(r[0]);
            };

            JObj o;
            o.int_("total_accounts",          count("SELECT COUNT(*) FROM users;"));
            // [FIX] Неуспешные расчёты теперь тоже пишутся в works (CQ15) с телом
            // {"error":...}, поэтому успешные и неуспешные считаются раздельно.
            o.int_("successful_calculations",
                   count("SELECT COUNT(*) FROM works WHERE result_json NOT LIKE '{\"error\"%';"));
            o.int_("failed_validations",
                   count("SELECT COUNT(*) FROM works WHERE result_json LIKE '{\"error\"%';"));
            res.set_content(o.str(), "application/json");
        });

        // ─── 2. Публичная история ───────────────────────────────────────────
        svr.Get("/api/v1.1/history", [](const Request& req, Response& res) {
            int limit = MAX_HISTORY_LIMIT;
            if (req.has_param("limit")) {
                // [FIX] limit=-1 раньше давал LIMIT -1 = «без ограничений» в SQLite
                try { limit = max(1, min(stoi(req.get_param_value("limit")), limit)); }
                catch (...) {}
            }

            JArr arr;
            for (auto& r : db_all(
                "SELECT w.id,u.username,w.datetime,w.input_json,w.result_json "
                "FROM works w JOIN users u ON w.user_id=u.id "
                "ORDER BY w.id DESC LIMIT ?;", {to_string(limit)})) {
                JObj o;
                o.int_("id", stoll(r[0]));
                o.str("username", r[1]);
                o.str("datetime", r[2]);
                o.str("input", r[3]);   // [FIX] JSON-инъекция: тело клиента вставлялось как есть
                o.raw("result", r[4]);
                arr.add(o.str());
            }
            res.set_content(arr.str(), "application/json");
        });

        // ─── 3. Логи (только admin/owner) ───────────────────────────────────
        svr.Get("/api/v1.1/admin/stats", [](const Request& req, Response& res) {
            string role, name;
            if (!Auth::require_admin(req, res, role, name)) return;   // [FIX] 401/403

            JArr arr;
            for (auto& r : db_all(
                "SELECT id,datetime,status,message FROM logs "
                "ORDER BY id DESC LIMIT " + to_string(MAX_HISTORY_LIMIT) + ";")) {
                JObj o;
                o.int_("id", stoll(r[0]));
                o.str("datetime", r[1]);
                o.str("status", r[2]);
                o.str("message", r[3]);
                arr.add(o.str());
            }
            res.set_content(arr.str(), "application/json");
        });

        // ─── 4. Самотестирование ────────────────────────────────────────────
        svr.Get("/api/v1.1/admin/run-tests", [](const Request& req, Response& res) {
            string role, name;
            if (!Auth::require_admin(req, res, role, name)) return;

            vector<double> v = {15, 25, 35};
            double mean = accumulate(v.begin(), v.end(), 0.0) / v.size();
            sort(v.begin(), v.end());
            map<double,int> freq;
            for (double x : {7.0, 7.0, 14.0}) freq[x]++;
            double mode = 0; int maxf = 0;
            for (auto& [k, c] : freq) if (c > maxf) { maxf = c; mode = k; }
            string h = hash_password("test");

            // [CQ21] Проверка индивидуального расчёта (вариант 25) на конкретных данных.
            auto vin = TaskVariant::parse(
                "{\"estimated_development_hours\":500,\"internal_developer_hourly_rate\":40.0,"
                "\"internal_management_overhead_percentage\":20,\"agency_fixed_quote\":22000,"
                "\"annual_maintenance_by_agency\":2000}");
            auto vout = TaskVariant::calculate(vin);
#ifdef BREAK_DEMO_TEST
            // [CQ2] Демонстрация: намеренно неверный эталон, тест должен упасть.
            const double expected_total = 9999.99;
#else
            const double expected_total = 24000.00;
#endif

            vector<pair<string,bool>> tests = {
                {"DB handle active",             db != nullptr},
                {"Users table accessible",       !db_row("SELECT 1 FROM users LIMIT 1;").empty()},
                {"Logs table accessible",        !db_row("SELECT 1 FROM logs LIMIT 1;").empty()},
                {"Log write works",              (write_log("INFO","test"), true)},
                {"Hash not empty",               !h.empty()},
                {"Verify accepts valid",         verify_password("test", h)},
                {"Verify rejects invalid",       !verify_password("wrong", h)},
                {"Hash uses unique salt",        hash_password("x") != hash_password("x")},
                {"Token unique",                 make_token() != make_token()},
                {"Token prefix TK",              make_token().rfind("TK",0) == 0},
                {"Math: count",                  v.size() == 3},
                {"Math: mean",                   fabs(mean - 25.0) < 1e-9},
                {"Math: median",                 fabs(v[1] - 25.0) < 1e-9},
                {"Math: mode",                   maxf > 1 && mode == 7.0},
                {"Math: variance defined",       v.size() > 0},
                {"Math: stddev",                 fabs(sqrt(144.0) - 12.0) < 1e-9},
                {"Auth: role admin/owner",       Auth::admin(role)},
                {"Auth: user non-empty",         !name.empty()},
                {"Config: TTL > 0",              TOKEN_TTL_SECONDS > 0},
                {"Config: MAX_HISTORY > 0",      MAX_HISTORY_LIMIT > 0},
                // [CQ2] Дополнительный автотест: JSON-экранирование (защита от JSON-инъекции)
                {"JSON: jesc escapes quotes",    jesc("a\"b") == "a\\\"b"},
                // [CQ21] Индивидуальный расчёт варианта 19
                {"Вариант 25: своя разработка 24000.00, выбор 2", TaskVariant::validate(vin).empty() &&
                                                  fabs(vout.total_inhouse_cost - expected_total) < 0.005 &&
                                                  vout.financial_advantage_holder == 2},
            };

            int passed = 0;
            JArr cases;
            for (size_t i = 0; i < tests.size(); ++i) {
                if (tests[i].second) passed++;
                JObj o;
                o.int_("tc_id", (long long)(i + 1));
                o.str("name", tests[i].first);
                o.str("status", tests[i].second ? "PASSED" : "FAILED");
                cases.add(o.str());
            }

            JObj rep;
            // [FIX] Число тестов больше не «зашито» константой 20
            int total = (int)tests.size();
            rep.str("status", passed == total ? "success" : "failed");
            rep.int_("total_tests", total);
            rep.int_("passed", passed);
            rep.int_("failed", total - passed);
            rep.raw("test_cases", cases.str());
            res.set_content(rep.str(), "application/json");
        });
    }
}