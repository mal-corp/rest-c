#pragma once
// ============================================================================
// ВАРИАНТ 19. Калькулятор ущерба и непрерывности бизнеса
//             (Business Impact & Downtime Quantifier).
//
// Тема: оценка финансовых последствий простоя информационной системы или
// бизнес-процесса (анализ воздействия на бизнес, BIA).
//
// Входные параметры (JSON):
//   hourly_operational_revenue (double) — выручка процесса в час, > 0.0
//   downtime_duration_hours    (double) — длительность простоя, ч, [0.01; 720.0]
//   sla_penalty_per_hour       (double) — штраф по SLA за час простоя, >= 0.0
//   data_recovery_flat_fee     (double) — разовая стоимость восстановления, >= 0.0
//
// Формулы:
//   lost_revenue                = hourly_operational_revenue * downtime_duration_hours
//   total_contractual_penalties = sla_penalty_per_hour * downtime_duration_hours
//   total_financial_impact      = lost_revenue + total_contractual_penalties
//                                 + data_recovery_flat_fee
//
// Выходные параметры (JSON, округление до 0.01):
//   lost_revenue, total_contractual_penalties, total_financial_impact
//
// Контрольный пример (из условия варианта):
//   Вход:  2000.0, 4.5, 500.0, 3000.0
//   Выход: 9000.00, 2250.00, 14250.00
//
// ВАЖНО: namespace должен называться TaskVariant — так работает task.hpp.
// Зависимости: только стандартная библиотека C++17.
// ============================================================================

#include <string>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cctype>
#include "../../json.hpp"

namespace TaskVariant {

    // ---- Константы варианта ------------------------------------------------
    inline constexpr double MIN_DOWNTIME_HOURS = 0.01;   // 36 секунд
    inline constexpr double MAX_DOWNTIME_HOURS = 720.0;  // 30 суток

    // Техническое ограничение: double хранит ~15–16 значащих цифр. Если каждая
    // денежная величина не больше 1e10, итог не превышает
    // 1e10 * 720 * 2 + 1e10 ≈ 1.4e13 и сохраняет точность до копейки.
    inline constexpr double MAX_MONEY = 1e10;

    // ---- Структура входных данных ------------------------------------------
    // parse_error заполняет parse(): нет поля, значение не число и т.п.
    // validate() возвращает эту ошибку первой.
    struct Input {
        double hourly_operational_revenue = 0.0;
        double downtime_duration_hours    = 0.0;
        double sla_penalty_per_hour       = 0.0;
        double data_recovery_flat_fee     = 0.0;
        std::string parse_error;          // "" — разбор успешен
    };

    // ---- Структура выходных данных -----------------------------------------
    struct Output {
        double lost_revenue                = 0.0;  // упущенная выручка
        double total_contractual_penalties = 0.0;  // штрафы по SLA
        double total_financial_impact      = 0.0;  // совокупный ущерб
        // [CQ6] Новое поле: средний ущерб за один час простоя
        double impact_per_hour             = 0.0;
    };

    // ---- Округление до копеек (половина — от нуля) ---------------------------
    // Каждая составляющая округляется до 0.01, а итог считается из уже
    // округлённых величин: так сумма в ответе всегда равна сумме слагаемых.
    inline double round2(double v) { return std::round(v * 100.0) / 100.0; }

    // ---- Расчёт по формулам варианта ---------------------------------------
    inline Output calculate(const Input& in) {
        Output out{};
        // 1. Упущенная выручка = выручка в час × часы простоя
        out.lost_revenue = round2(in.hourly_operational_revenue * in.downtime_duration_hours);
        // 2. Договорные штрафы = штраф в час × часы простоя
        out.total_contractual_penalties = round2(in.sla_penalty_per_hour * in.downtime_duration_hours);
        // 3. Совокупный ущерб = выручка + штрафы + разовое восстановление
        out.total_financial_impact = round2(out.lost_revenue
                                          + out.total_contractual_penalties
                                          + round2(in.data_recovery_flat_fee));
        // [CQ6] total / downtime_duration_hours
        out.impact_per_hour = round2(out.total_financial_impact / in.downtime_duration_hours);
        return out;
    }

    // ---- Валидация ---------------------------------------------------------
    // Возвращает "" если всё в порядке, иначе текст ошибки.
    // Условия записаны как !(условие_допустимости): так отсекается и NaN.
    inline std::string validate(const Input& in) {
        // 1. Ошибки разбора (неполные / неверные данные)
        if (!in.parse_error.empty())
            return in.parse_error;

        // 2. Ограничения варианта
        if (!(in.hourly_operational_revenue > 0.0))
            return "hourly_operational_revenue must be > 0.0";
        if (!(in.downtime_duration_hours >= MIN_DOWNTIME_HOURS &&
              in.downtime_duration_hours <= MAX_DOWNTIME_HOURS))
            return "downtime_duration_hours must be in [0.01, 720.0]";
        if (!(in.sla_penalty_per_hour >= 0.0))
            return "sla_penalty_per_hour must be >= 0.0";
        if (!(in.data_recovery_flat_fee >= 0.0))
            return "data_recovery_flat_fee must be >= 0.0";

        // [CQ5] Новое условие: штраф по SLA за час не может превышать выручку
        // процесса за час (иначе договор SLA экономически бессмыслен)
        if (in.sla_penalty_per_hour > in.hourly_operational_revenue)
            return "sla_penalty_per_hour must not exceed hourly_operational_revenue";

        // 3. Технические ограничения (точность double)
        if (in.hourly_operational_revenue > MAX_MONEY)
            return "hourly_operational_revenue must be <= 1e10";
        if (in.sla_penalty_per_hour > MAX_MONEY)
            return "sla_penalty_per_hour must be <= 1e10";
        if (in.data_recovery_flat_fee > MAX_MONEY)
            return "data_recovery_flat_fee must be <= 1e10";

        return "";
    }

    // ---- Разбор JSON -------------------------------------------------------
    namespace detail {
        enum class Read { Ok, Missing, NotNumber };

        // Находит "key": <число>. Число читается строго по правилам JSON:
        // строки, true/false/null, inf/nan и мусор после числа — ошибка.
        inline Read read_number(const std::string& body, const std::string& key,
                                double& value) {
            const std::string quoted = "\"" + key + "\"";
            size_t p = body.find(quoted);
            if (p == std::string::npos) return Read::Missing;
            p += quoted.size();
            while (p < body.size() && std::isspace((unsigned char)body[p])) ++p;
            if (p >= body.size() || body[p] != ':') return Read::Missing;
            ++p;
            while (p < body.size() && std::isspace((unsigned char)body[p])) ++p;
            if (p >= body.size()) return Read::NotNumber;

            char c = body[p];
            if (!(c == '-' || (c >= '0' && c <= '9'))) return Read::NotNumber;

            const char* begin = body.c_str() + p;
            char* end = nullptr;
            double v = std::strtod(begin, &end);
            if (end == begin || !std::isfinite(v)) return Read::NotNumber;

            size_t q = p + (size_t)(end - begin);
            while (q < body.size() && std::isspace((unsigned char)body[q])) ++q;
            if (q < body.size() && body[q] != ',' && body[q] != '}') return Read::NotNumber;

            value = v;
            return Read::Ok;
        }
    }

    inline Input parse(const std::string& body) {
        Input in{};

        size_t first = body.find_first_not_of(" \t\r\n");
        size_t last  = body.find_last_not_of(" \t\r\n");
        if (first == std::string::npos || body[first] != '{' || body[last] != '}') {
            in.parse_error = "request body must be a JSON object";
            return in;
        }

        auto take = [&](const std::string& key, double& dst) {
            if (!in.parse_error.empty()) return;
            auto r = detail::read_number(body, key, dst);
            if (r == detail::Read::Missing)   in.parse_error = "missing field: " + key;
            if (r == detail::Read::NotNumber) in.parse_error = key + " must be a number";
        };

        take("hourly_operational_revenue", in.hourly_operational_revenue);
        take("downtime_duration_hours",    in.downtime_duration_hours);
        take("sla_penalty_per_hour",       in.sla_penalty_per_hour);
        take("data_recovery_flat_fee",     in.data_recovery_flat_fee);
        return in;
    }

    // ---- Формирование JSON-ответа (деньги — до копеек) ----------------------
    inline std::string money(double v) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%.2f", v);
        return std::string(buf);
    }

    inline std::string to_json(const Output& out) {
        JObj o;
        o.raw("lost_revenue",                money(out.lost_revenue));
        o.raw("total_contractual_penalties", money(out.total_contractual_penalties));
        o.raw("total_financial_impact",      money(out.total_financial_impact));
        o.raw("impact_per_hour",             money(out.impact_per_hour));   // [CQ6]
        return o.str();
    }

} // namespace TaskVariant
