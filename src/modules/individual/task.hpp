#pragma once
// ============================================================================
// МОДУЛЬ INDIVIDUAL: каркас роута.
// Не содержит математики — только вызовы функций варианта.
//
// Эндпоинты модуля:
//   POST /api/v1.1/works/calc-individual       — расчёт (токен обязателен)
//   GET  /api/v1.1/works/history-individual    — история расчётов варианта
//   GET  /api/v1.1/admin/run-tests-individual  — 20 автотестов (admin/owner)
// ============================================================================

#include <string>
#include <vector>
#include <cmath>
#include "../../lib/httplib.h"
#include "../../database.hpp"
#include "../../json.hpp"
#include "../../routes/auth.hpp"

// ────────────────────────────────────────────────────────────────────────────
// ПОДКЛЮЧИТЕ СВОЙ ВАРИАНТ ЗДЕСЬ (замените одну строку).
// ────────────────────────────────────────────────────────────────────────────
// #include "variant_roi.hpp"
#include "variant_mine.hpp"

namespace Individual {
    using namespace std;
    using namespace httplib;

    // Метка, по которой записи варианта 19 отличаются в общей таблице works
    // от записей демо-модуля статистики.
    inline const char* VARIANT_MARK = "%\"hourly_operational_revenue\"%";

    // ---- Блок автотестов модуля (20 проверок) -----------------------------
    struct TestCase { string group, name; bool ok; };

    inline vector<TestCase> run_variant_tests() {
        using namespace TaskVariant;
        auto near = [](double a, double b) { return fabs(a - b) < 0.005; };
        auto ok   = [](const string& b) { return validate(parse(b)).empty(); };
        auto bad  = [](const string& b) { return !validate(parse(b)).empty(); };
        auto body = [](const string& rev, const string& hrs,
                       const string& pen, const string& fee) {
            return "{\"hourly_operational_revenue\":" + rev +
                   ",\"downtime_duration_hours\":" + hrs +
                   ",\"sla_penalty_per_hour\":" + pen +
                   ",\"data_recovery_flat_fee\":" + fee + "}";
        };

        Output c    = calculate(parse(body("2000.0", "4.5", "500.0", "3000.0")));
        Output nosl = calculate(parse(body("1200", "2.5", "0", "0")));
        Output lo   = calculate(parse(body("100", "0.01", "0", "0")));
        Output hi   = calculate(parse(body("1e10", "720", "1e10", "1e10")));

        return {
            // ── Корректные данные ──
            {"correct", "Control example: lost_revenue = 9000.00",                 near(c.lost_revenue, 9000.0)},
            {"correct", "Control example: total_contractual_penalties = 2250.00",  near(c.total_contractual_penalties, 2250.0)},
            {"correct", "Control example: total_financial_impact = 14250.00",      near(c.total_financial_impact, 14250.0)},
            {"correct", "Control example: JSON response format",
                to_json(c) == "{\"lost_revenue\":9000.00,\"total_contractual_penalties\":2250.00,\"total_financial_impact\":14250.00}"},
            {"correct", "No SLA and no recovery fee: impact = lost revenue = 3000.00",
                near(nosl.total_contractual_penalties, 0.0) && near(nosl.total_financial_impact, 3000.0)},
            // ── Граничные значения ──
            {"boundary", "Lower bounds accepted: T = 0.01, penalty = 0, fee = 0, impact = 1.00",
                ok(body("100", "0.01", "0", "0")) && near(lo.total_financial_impact, 1.0)},
            {"boundary", "Upper bounds accepted: T = 720, money = 1e10, impact = 14410000000000.00",
                ok(body("1e10", "720", "1e10", "1e10")) && to_json(hi).find("\"total_financial_impact\":14410000000000.00") != string::npos},
            {"boundary", "downtime_duration_hours = 0.0099 rejected",  bad(body("2000", "0.0099", "500", "3000"))},
            {"boundary", "downtime_duration_hours = 720.01 rejected",  bad(body("2000", "720.01", "500", "3000"))},
            {"boundary", "hourly_operational_revenue = 0 rejected",    bad(body("0", "4.5", "500", "3000"))},
            {"boundary", "sla_penalty_per_hour = -0.01 rejected",      bad(body("2000", "4.5", "-0.01", "3000"))},
            {"boundary", "data_recovery_flat_fee = -0.01 rejected",    bad(body("2000", "4.5", "500", "-0.01"))},
            // ── Неверные данные ──
            {"invalid", "Negative revenue and negative downtime rejected",
                bad(body("-2000", "4.5", "500", "3000")) && bad(body("2000", "-4.5", "500", "3000"))},
            {"invalid", "Text instead of number rejected",             bad(body("2000", "\"4.5\"", "500", "3000"))},
            {"invalid", "null / true rejected",
                bad(body("2000", "4.5", "null", "3000")) && bad(body("2000", "4.5", "500", "true"))},
            {"invalid", "Garbage after number rejected (4.5h)",        bad(body("2000", "4.5h", "500", "3000"))},
            {"invalid", "Overflow 1e400 and NaN rejected",
                bad(body("1e400", "4.5", "500", "3000")) && bad(body("2000", "-nan", "500", "3000"))},
            {"invalid", "Money above technical limit 1e10 rejected",
                bad(body("2e10", "4.5", "500", "3000")) && bad(body("2000", "4.5", "500", "2e10"))},
            // ── Неполные данные ──
            {"incomplete", "Missing data_recovery_flat_fee rejected",
                bad("{\"hourly_operational_revenue\":2000,\"downtime_duration_hours\":4.5,\"sla_penalty_per_hour\":500}")},
            {"incomplete", "Empty body / empty object / not JSON rejected", bad("") && bad("{}") && bad("hello")},
        };
    }

    inline void init_routes(Server& svr) {

        // ─── POST /works/calc-individual ────────────────────────────────────
        svr.Post("/api/v1.1/works/calc-individual", [](const Request& req, Response& res) {
            string role, name;
            int uid = Auth::auth(req, role, name);
            if (!uid) { Auth::deny401(res); return; }

            auto in = TaskVariant::parse(req.body);

            string err = TaskVariant::validate(in);
            if (!err.empty()) {
                JObj o; o.str("error", err);
                // [CQ15] Неуспешный расчёт сохраняется в works с текстом ошибки,
                // [FIX]  а также фиксируется в журнале (статус VALIDATION).
                db_run("INSERT INTO works (user_id,datetime,input_json,result_json) "
                       "VALUES (?,?,?,?);",
                       {to_string(uid), now_iso(), req.body, o.str()});
                write_log("VALIDATION", "calc-individual by " + name + ": " + err);
                res.status = 400;
                res.set_content(o.str(), "application/json");
                return;
            }

            auto out = TaskVariant::calculate(in);
            string result = TaskVariant::to_json(out);

            db_run("INSERT INTO works (user_id,datetime,input_json,result_json) "
                   "VALUES (?,?,?,?);",
                   {to_string(uid), now_iso(), req.body, result});
            res.set_content(result, "application/json");
        });

        // ─── GET /works/history-individual ──────────────────────────────────
        svr.Get("/api/v1.1/works/history-individual", [](const Request& req, Response& res) {
            string role, name;
            int uid = Auth::auth(req, role, name);
            if (!uid) { Auth::deny401(res); return; }

            int limit = MAX_HISTORY_LIMIT;
            if (req.has_param("limit")) {
                try { limit = max(1, min(stoi(req.get_param_value("limit")), limit)); }
                catch (...) {}
            }

            JArr arr;
            // [FIX] Раньше выводились и записи демо-модуля; теперь — только
            // записи варианта (по ключу hourly_operational_revenue). Запрос параметризован.
            for (auto& r : db_all(
                "SELECT id,datetime,input_json,result_json FROM works "
                "WHERE user_id=? AND input_json LIKE ? "
                "ORDER BY id DESC LIMIT ?;",
                {to_string(uid), VARIANT_MARK, to_string(limit)})) {
                JObj o;
                o.int_("id", stoll(r[0]));
                o.str("datetime", r[1]);
                o.str("input_raw", r[2]);      // тело могло быть невалидным JSON
                o.raw("result", r[3]);
                arr.add(o.str());
            }
            res.set_content(arr.str(), "application/json");
        });

        // ─── GET /admin/run-tests-individual ────────────────────────────────
        svr.Get("/api/v1.1/admin/run-tests-individual", [](const Request& req, Response& res) {
            string role, name;
            if (!Auth::require_admin(req, res, role, name)) return;

            auto tests = run_variant_tests();
            int passed = 0;
            JArr cases;
            for (size_t i = 0; i < tests.size(); ++i) {
                if (tests[i].ok) passed++;
                JObj o;
                o.int_("tc_id", (long long)(i + 1));
                o.str("group", tests[i].group);
                o.str("name", tests[i].name);
                o.str("status", tests[i].ok ? "PASSED" : "FAILED");
                cases.add(o.str());
            }
            int total = (int)tests.size();
            JObj rep;
            rep.str("module", "Variant 19: Business Impact & Downtime Quantifier");
            rep.str("status", passed == total ? "success" : "failed");
            rep.int_("total_tests", total);
            rep.int_("passed", passed);
            rep.int_("failed", total - passed);
            rep.raw("test_cases", cases.str());
            res.set_content(rep.str(), "application/json");
        });
    }
}
