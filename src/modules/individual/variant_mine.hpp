#pragma once
/*
 * Индивидуальное задание, вариант 25.
 * «Анализатор аутсорсинга против инхаус-разработки» (Make-or-Buy Software Evaluator).
 *
 * Модуль сравнивает два способа получить программный продукт:
 *   - сделать своими силами: часы разработки * ставка программиста,
 *     плюс накладные расходы на управление в процентах;
 *   - заказать у студии: фиксированная цена плюс годовая поддержка.
 *   total_inhouse_cost      = hours * rate * (1 + overhead / 100)
 *   total_agency_cost_year1 = quote + maintenance
 *   financial_advantage_holder = 1, если своя разработка дешевле, иначе 2
 *   (при равенстве выбирается студия: меньше внутренних рисков).
 *
 * Поля запроса и допустимые значения:
 *   estimated_development_hours             от 10 до 10000
 *   internal_developer_hourly_rate          > 0
 *   internal_management_overhead_percentage от 0 до 150
 *   agency_fixed_quote                      > 0
 *   annual_maintenance_by_agency            >= 0
 * Дополнительно: денежные поля не больше 1e9 (см. MONEY_LIMIT).
 *
 * Пример из задания: 500 / 40 / 20 / 22000 / 2000 -> 24000.00 / 24000.00 / 2
 *
 * Суммы считаются в целых копейках (long long), поэтому сравнение двух
 * стоимостей точное: равенство в примере не «плывёт» из-за округления double.
 *
 * task.hpp ожидает namespace TaskVariant с функциями
 * parse / validate / calculate / to_json. Внешних библиотек нет, только C++17.
 */

#include <string>
#include <map>
#include <cmath>
#include <cctype>
#include <charconv>
#include <system_error>
#include "../../json.hpp"

namespace TaskVariant {

// Предел денежных величин. Самая дорогая своя разработка:
// 1e4 ч * 1e9 руб. * 2.5 = 2.5e13 руб. = 2.5e15 коп. < 2^53, то есть
// произведение в double ещё точно до копейки.
constexpr double KOPECKS     = 100.0;
constexpr double MONEY_LIMIT = 1e9;
constexpr double HOURS_MIN   = 10.0;
constexpr double HOURS_MAX   = 10000.0;
constexpr double OVERHEAD_MAX = 150.0;   // %

constexpr int INHOUSE = 1;   // выгоднее своя разработка
constexpr int AGENCY  = 2;   // выгоднее студия (в том числе при равенстве)

struct Input {
    double estimated_development_hours             = 0;
    double internal_developer_hourly_rate          = 0;
    double internal_management_overhead_percentage = 0;
    double agency_fixed_quote                      = 0;
    double annual_maintenance_by_agency            = 0;
    std::string parse_error;     // непусто, если тело не удалось разобрать
};

struct Output {
    double total_inhouse_cost      = 0;   // руб.
    double total_agency_cost_year1 = 0;   // руб.
    int    financial_advantage_holder = AGENCY;
    long long inhouse_kop = 0, agency_kop = 0;   // те же суммы в копейках
    // [КВ 6] Новое поле: на сколько выбранный вариант дешевле другого.
    long long saving_kop = 0;
};

// ---------------------------------------------------------------------------
// Разбор тела запроса.
// Тело просматривается один раз как JSON-объект: пары "ключ": значение
// собираются в словарь (значение хранится как исходный текст), затем каждое
// из пяти обязательных полей превращается в число через std::from_chars.
// ---------------------------------------------------------------------------
namespace scan {

    using Pairs = std::map<std::string, std::string>;

    inline void skip_ws(const std::string& s, size_t& i) {
        while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    }

    // Строка в кавычках; i стоит на открывающей кавычке. Возвращает false,
    // если закрывающей кавычки нет.
    inline bool read_string(const std::string& s, size_t& i, std::string& out) {
        out.clear();
        for (++i; i < s.size(); ++i) {
            if (s[i] == '\\' && i + 1 < s.size()) { out += s[i]; out += s[++i]; continue; }
            if (s[i] == '"') { ++i; return true; }
            out += s[i];
        }
        return false;
    }

    // Любое значение JSON в виде исходного текста: строка, вложенный
    // объект/массив (по балансу скобок) или «голый» литерал (число, true...).
    inline bool read_value(const std::string& s, size_t& i, std::string& raw) {
        size_t from = i;
        if (i >= s.size()) return false;
        if (s[i] == '"') {
            std::string tmp;
            if (!read_string(s, i, tmp)) return false;
        } else if (s[i] == '{' || s[i] == '[') {
            int depth = 0;
            std::string tmp;
            while (i < s.size()) {
                char c = s[i];
                if (c == '"') { if (!read_string(s, i, tmp)) return false; continue; }
                if (c == '{' || c == '[') ++depth;
                if (c == '}' || c == ']') --depth;
                ++i;
                if (depth == 0) break;
            }
            if (depth != 0) return false;
        } else {
            while (i < s.size() && s[i] != ',' && s[i] != '}' &&
                   !std::isspace(static_cast<unsigned char>(s[i]))) ++i;
        }
        raw = s.substr(from, i - from);
        return !raw.empty();
    }

    // Возвращает "" или текст ошибки.
    inline std::string read_object(const std::string& s, Pairs& pairs) {
        const std::string bad = "body: JSON object expected";
        size_t i = 0;
        skip_ws(s, i);
        if (i >= s.size() || s[i] != '{') return bad;
        ++i;
        skip_ws(s, i);
        if (i < s.size() && s[i] == '}') { ++i; }
        else {
            for (;;) {
                skip_ws(s, i);
                std::string key, raw;
                if (i >= s.size() || s[i] != '"' || !read_string(s, i, key)) return bad;
                skip_ws(s, i);
                if (i >= s.size() || s[i] != ':') return bad;
                ++i;
                skip_ws(s, i);
                if (!read_value(s, i, raw)) return bad;
                if (!pairs.emplace(key, raw).second) return key + ": duplicate key";
                skip_ws(s, i);
                if (i < s.size() && s[i] == ',') { ++i; continue; }
                if (i < s.size() && s[i] == '}') { ++i; break; }
                return bad;
            }
        }
        skip_ws(s, i);
        return i == s.size() ? "" : bad;
    }

    // Текст литерала -> конечное число. Строки, null, true, NaN, бесконечность,
    // переполнение и «хвосты» вроде 4.5h отклоняются.
    inline bool to_number(const std::string& raw, double& value) {
        if (raw.empty() || !(raw[0] == '-' || std::isdigit(static_cast<unsigned char>(raw[0]))))
            return false;
        double v = 0;
        auto [end, ec] = std::from_chars(raw.data(), raw.data() + raw.size(), v);
        if (ec != std::errc() || end != raw.data() + raw.size() || !std::isfinite(v))
            return false;
        value = v;
        return true;
    }
}

inline Input parse(const std::string& body) {
    Input in;
    scan::Pairs pairs;
    in.parse_error = scan::read_object(body, pairs);
    if (!in.parse_error.empty()) return in;

    const std::pair<const char*, double Input::*> fields[] = {
        {"estimated_development_hours",             &Input::estimated_development_hours},
        {"internal_developer_hourly_rate",          &Input::internal_developer_hourly_rate},
        {"internal_management_overhead_percentage", &Input::internal_management_overhead_percentage},
        {"agency_fixed_quote",                      &Input::agency_fixed_quote},
        {"annual_maintenance_by_agency",            &Input::annual_maintenance_by_agency},
    };
    for (const auto& [name, member] : fields) {
        auto it = pairs.find(name);
        if (it == pairs.end()) { in.parse_error = std::string(name) + ": field is required"; break; }
        if (!scan::to_number(it->second, in.*member)) {
            in.parse_error = std::string(name) + ": numeric value expected";
            break;
        }
    }
    return in;
}

// ---------------------------------------------------------------------------
// Проверка значений. Правила записаны таблицей: условие и сообщение.
// Условие задаёт ДОПУСТИМОЕ значение, поэтому NaN тоже не проходит.
// ---------------------------------------------------------------------------
inline std::string validate(const Input& in) {
    if (!in.parse_error.empty()) return in.parse_error;

    struct Rule { bool ok; const char* message; };
    const double hrs = in.estimated_development_hours, rate = in.internal_developer_hourly_rate,
                 ovh = in.internal_management_overhead_percentage,
                 quote = in.agency_fixed_quote, maint = in.annual_maintenance_by_agency;
    const Rule rules[] = {
        {hrs >= HOURS_MIN && hrs <= HOURS_MAX, "estimated_development_hours: value must be between 10 and 10000"},
        {rate > 0,                             "internal_developer_hourly_rate: value must be greater than 0"},
        {ovh >= 0 && ovh <= OVERHEAD_MAX,      "internal_management_overhead_percentage: value must be between 0 and 150"},
        {quote > 0,                            "agency_fixed_quote: value must be greater than 0"},
        {maint >= 0,                           "annual_maintenance_by_agency: value must not be negative"},
        // [КВ 5] Новое условие: годовая поддержка не может стоить дороже самой разработки.
        {maint <= quote,                       "annual_maintenance_by_agency: must not exceed agency_fixed_quote"},
        {rate <= MONEY_LIMIT,                  "internal_developer_hourly_rate: value exceeds technical limit 1e9"},
        {quote <= MONEY_LIMIT,                 "agency_fixed_quote: value exceeds technical limit 1e9"},
        {maint <= MONEY_LIMIT,                 "annual_maintenance_by_agency: value exceeds technical limit 1e9"},
    };
    for (const Rule& r : rules)
        if (!r.ok) return r.message;
    return "";
}

// ---------------------------------------------------------------------------
// Расчёт. Вызывается только для данных, прошедших validate().
// ---------------------------------------------------------------------------
inline long long kopecks(double rubles) { return std::llround(rubles * KOPECKS); }

inline Output calculate(const Input& in) {
    Output r;
    const double factor = 1.0 + in.internal_management_overhead_percentage / 100.0;
    r.inhouse_kop = kopecks(in.estimated_development_hours * in.internal_developer_hourly_rate * factor);
    r.agency_kop  = kopecks(in.agency_fixed_quote) + kopecks(in.annual_maintenance_by_agency);
    // Строго меньше: при равной цене выбирается студия.
    r.financial_advantage_holder = r.inhouse_kop < r.agency_kop ? INHOUSE : AGENCY;
    r.saving_kop = r.inhouse_kop > r.agency_kop ? r.inhouse_kop - r.agency_kop
                                                : r.agency_kop - r.inhouse_kop;   // [КВ 6]

    r.total_inhouse_cost      = r.inhouse_kop / KOPECKS;
    r.total_agency_cost_year1 = r.agency_kop / KOPECKS;
    return r;
}

// 1234567 коп. -> "12345.67" (целочисленно, без ошибок округления double).
inline std::string rubles_text(long long kop) {
    std::string sign = kop < 0 ? "-" : "";
    long long a = kop < 0 ? -kop : kop;
    std::string cents = std::to_string(a % 100);
    if (cents.size() < 2) cents = "0" + cents;
    return sign + std::to_string(a / 100) + "." + cents;
}

inline std::string to_json(const Output& r) {
    JObj o;
    o.raw("total_inhouse_cost",         rubles_text(r.inhouse_kop));
    o.raw("total_agency_cost_year1",    rubles_text(r.agency_kop));
    o.int_("financial_advantage_holder", r.financial_advantage_holder);
    o.raw("advantage_amount",            rubles_text(r.saving_kop));   // [КВ 6]
    return o.str();
}

} // namespace TaskVariant
