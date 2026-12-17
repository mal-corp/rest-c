// ВАРИАНТ 26: Генератор последовательностей Фибоначчи с анализом характеристик
#pragma once

#include <string>
#include <vector>
#include <sstream>
#include <iomanip>
#include <limits>
#include <cctype>
#include "../../json.hpp"

namespace TaskVariant {

    struct Input {
        int count;                                    // количество_элементов (от 1 до 1000)
        std::vector<unsigned long long> initial;      // начальные_значения ([0, 1] по умолчанию)
    };

    struct Output {
        std::string sequence;     // "Последовательность: ..."
        std::string sum;          // "Сумма: X"
        std::string average;      // "Среднее: Y.yy"
    };

    inline std::string validate(const Input& in) {
        if (in.count < 1 || in.count > 1000)
            return "count must be in, got: " + std::to_string(in.count);
        if (in.initial.size() < 2)
            return "initial values array must contain at least 2 elements";
        return "";
    }

    inline Output calculate(const Input& in) {
        Output out{};

        auto safe_add = [](unsigned long long a, unsigned long long b, unsigned long long& res) -> bool {
            if (a > std::numeric_limits<unsigned long long>::max() - b) {
                return false;
            }
            res = a + b;
            return true;
        };

        std::vector<unsigned long long> seq;
        seq.reserve(in.count);

        // 1. Инициализация первых двух элементов
        seq.push_back(in.initial[0]);
        if (in.count >= 2) {
            seq.push_back(in.initial[1]);
        }

        // 2. Последовательное вычисление элементов + 4. Проверка на переполнение
        bool overflow = false;
        for (int i = 2; i < in.count; ++i) {
            unsigned long long next_val = 0;
            if (!safe_add(seq[i - 1], seq[i - 2], next_val)) {
                overflow = true;
                break;
            }
            seq.push_back(next_val);
        }

        // 3. Расчет суммы и среднего значения + 4. Проверка на переполнение суммы
        unsigned long long total_sum = 0;
        size_t valid_count = 0;
        for (unsigned long long val : seq) {
            unsigned long long new_sum = 0;
            if (!safe_add(total_sum, val, new_sum)) {
                overflow = true;
                break;
            }
            total_sum = new_sum;
            valid_count++;
        }

        double avg_val = (valid_count > 0) ? static_cast<double>(total_sum) / valid_count : 0.0;

        // 5. Форматирование вывода с разделителями
        std::ostringstream seq_ss;
        seq_ss << "Последовательность: ";
        for (size_t i = 0; i < valid_count; ++i) {
            seq_ss << seq[i];
            if (i + 1 < valid_count) {
                seq_ss << ",";
            }
        }
        if (overflow) {
            seq_ss << " (остановлено из-за переполнения)";
        }

        std::ostringstream sum_ss;
        sum_ss << "Сумма: " << total_sum;

        std::ostringstream avg_ss;
        avg_ss << "Среднее: " << std::fixed << std::setprecision(2) << avg_val;

        out.sequence = seq_ss.str();
        out.sum      = sum_ss.str();
        out.average  = avg_ss.str();

        return out;
    }

    inline Input parse(const std::string& body) {
        Input in{};
        in.count = 0;
        in.initial = {0, 1};

        // Поиск числа после ключа (игнорируя пробелы, кавычки и двоеточие)
        auto extract_int = [&](const std::string& key) -> bool {
            size_t p = body.find(key);
            if (p == std::string::npos) return false;
            p = body.find(':', p + key.size());
            if (p == std::string::npos) return false;
            p++;
            while (p < body.size() && !std::isdigit(static_cast<unsigned char>(body[p])) && body[p] != '-') {
                p++;
            }
            if (p >= body.size()) return false;
            try {
                in.count = std::stoi(body.substr(p));
                return true;
            } catch (...) {
                return false;
            }
        };

        if (!extract_int("\"count\"")) {
            extract_int("\"количество_элементов\"");
        }

        // Парсинг массива начальных значений
        size_t p_init = body.find("\"initial\"");
        if (p_init == std::string::npos) {
            p_init = body.find("\"начальные_значения\"");
        }
        if (p_init != std::string::npos) {
            size_t open_b = body.find('[', p_init);
            size_t close_b = body.find(']', open_b);
            if (open_b != std::string::npos && close_b != std::string::npos) {
                std::string arr_str = body.substr(open_b + 1, close_b - open_b - 1);
                std::vector<unsigned long long> parsed_init;
                std::stringstream ss(arr_str);
                std::string item;
                while (std::getline(ss, item, ',')) {
                    size_t s = item.find_first_not_of(" \t\r\n");
                    if (s != std::string::npos) {
                        if (item[s] == '-') { parsed_init.clear(); break; }
                        try {
                            parsed_init.push_back(std::stoull(item.substr(s)));
                        } catch (...) {
                            parsed_init.clear();
                            break;
                        }
                    }
                }
                if (!parsed_init.empty()) {
                    in.initial = parsed_init;
                }
            }
        }

        return in;
    }

    inline std::string to_json(const Output& out) {
        JObj o;
        o.str("sequence", out.sequence);
        o.str("sum", out.sum);
        o.str("average", out.average);
        return o.str();
    }

} 
