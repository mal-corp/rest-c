#pragma once
// ============================================================================
// МОДУЛЬ INDIVIDUAL: каркас роута.
// Не содержит математики — только вызовы функций варианта.
//
// Маршруты (все требуют токен):
//   POST /api/v1.1/works/calc-individual      сравнение «сделать или купить»
//   GET  /api/v1.1/works/history-individual   свои расчёты по варианту 25
//   GET  /api/v1.1/admin/run-tests-individual самопроверка модуля, только admin/owner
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

    // Записи варианта 25 в общей таблице works узнаются по имени первого поля.
    inline const char* VARIANT_MARK = "%\"estimated_development_hours\"%";

    // ---- Самопроверка модуля ----------------------------------------------
    // Каждый случай — тело запроса и ожидаемый исход: либо точный JSON-ответ,
    // либо отказ (validate вернула текст ошибки). HTTP не используется.
    struct TestCase { string group, name; bool ok; };

    inline string req25(const string& hrs, const string& rate, const string& ovh,
                        const string& quote, const string& maint) {
        return "{\"estimated_development_hours\":" + hrs + ",\"internal_developer_hourly_rate\":" + rate +
               ",\"internal_management_overhead_percentage\":" + ovh + ",\"agency_fixed_quote\":" + quote +
               ",\"annual_maintenance_by_agency\":" + maint + "}";
    }
    // Ответ модуля на тело запроса: JSON результата или "" при отказе.
    inline string answer25(const string& body) {
        auto in = TaskVariant::parse(body);
        if (!TaskVariant::validate(in).empty()) return "";
        return TaskVariant::to_json(TaskVariant::calculate(in));
    }
    inline string json25(const string& inhouse, const string& agency, int holder) {
        return "{\"total_inhouse_cost\":" + inhouse + ",\"total_agency_cost_year1\":" + agency +
               ",\"financial_advantage_holder\":" + to_string(holder) + "}";
    }

    inline vector<TestCase> run_variant_tests() {
        const string ctrl = req25("500", "40.0", "20", "22000", "2000");
        auto out = TaskVariant::calculate(TaskVariant::parse(ctrl));
        auto refused = [](const string& b) { return answer25(b).empty(); };

        vector<TestCase> t;
        // Корректные данные
        t.push_back({"correct", "Контрольный пример: своя разработка 24000.00", out.inhouse_kop == 2400000});
        t.push_back({"correct", "Контрольный пример: студия за первый год 24000.00", out.agency_kop == 2400000});
        t.push_back({"correct", "Равная цена: выбирается студия (2)", out.financial_advantage_holder == 2});
        t.push_back({"correct", "Контрольный пример: ответ JSON целиком", answer25(ctrl) == json25("24000.00", "24000.00", 2)});
        t.push_back({"correct", "Своя разработка дешевле на копейку: выбор 1",
                     answer25(req25("100", "30", "0", "2999.99", "0.02")) == json25("3000.00", "3000.01", 1)});
        // Граничные значения
        t.push_back({"boundary", "Нижние границы: 10 ч, накладные 0 %, поддержка 0",
                     answer25(req25("10", "50", "0", "1000", "0")) == json25("500.00", "1000.00", 1)});
        t.push_back({"boundary", "Верхние границы: 10000 ч, 150 %, суммы 1e9",
                     answer25(req25("10000", "1e9", "150", "1e9", "1e9")) == json25("25000000000000.00", "2000000000.00", 2)});
        t.push_back({"boundary", "Часы 9.99 и 10000.01 отклоняются",
                     refused(req25("9.99", "40", "20", "22000", "2000")) && refused(req25("10000.01", "40", "20", "22000", "2000"))});
        t.push_back({"boundary", "Накладные -0.01 % и 150.01 % отклоняются",
                     refused(req25("500", "40", "-0.01", "22000", "2000")) && refused(req25("500", "40", "150.01", "22000", "2000"))});
        t.push_back({"boundary", "Ставка 0 отклоняется", refused(req25("500", "0", "20", "22000", "2000"))});
        t.push_back({"boundary", "Цена студии 0 отклоняется", refused(req25("500", "40", "20", "0", "2000"))});
        t.push_back({"boundary", "Поддержка -0.01 отклоняется", refused(req25("500", "40", "20", "22000", "-0.01"))});
        // Неверные данные
        t.push_back({"invalid", "Отрицательные часы и ставка отклоняются",
                     refused(req25("-500", "40", "20", "22000", "2000")) && refused(req25("500", "-40", "20", "22000", "2000"))});
        t.push_back({"invalid", "Число в кавычках, null и true отклоняются",
                     refused(req25("\"500\"", "40", "20", "22000", "2000")) && refused(req25("500", "null", "20", "22000", "2000")) &&
                     refused(req25("500", "40", "true", "22000", "2000"))});
        t.push_back({"invalid", "Хвост после числа (500h) отклоняется", refused(req25("500h", "40", "20", "22000", "2000"))});
        t.push_back({"invalid", "Переполнение 1e400 и -nan отклоняются",
                     refused(req25("500", "1e400", "20", "22000", "2000")) && refused(req25("500", "40", "-nan", "22000", "2000"))});
        t.push_back({"invalid", "Суммы больше 1e9 отклоняются",
                     refused(req25("500", "2e9", "20", "22000", "2000")) && refused(req25("500", "40", "20", "2e9", "2000"))});
        t.push_back({"invalid", "Повтор ключа отклоняется",
                     refused("{\"estimated_development_hours\":500,\"estimated_development_hours\":600,\"internal_developer_hourly_rate\":40,"
                             "\"internal_management_overhead_percentage\":20,\"agency_fixed_quote\":22000,\"annual_maintenance_by_agency\":2000}")});
        // Неполные данные
        t.push_back({"incomplete", "Нет поля annual_maintenance_by_agency",
                     refused("{\"estimated_development_hours\":500,\"internal_developer_hourly_rate\":40,"
                             "\"internal_management_overhead_percentage\":20,\"agency_fixed_quote\":22000}")});
        t.push_back({"incomplete", "Пустое тело, {} и не-JSON отклоняются",
                     refused("") && refused("{}") && refused("hello")});
        return t;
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
            // [FIX] Отбираются только расчёты варианта 25 (демо-модуль сюда не попадает);
            // все значения передаются в запрос параметрами.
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
            rep.str("module", "Вариант 25: сделать или купить (Make-or-Buy)");
            rep.str("status", passed == total ? "success" : "failed");
            rep.int_("total_tests", total);
            rep.int_("passed", passed);
            rep.int_("failed", total - passed);
            rep.raw("test_cases", cases.str());
            res.set_content(rep.str(), "application/json");
        });
    }
}
