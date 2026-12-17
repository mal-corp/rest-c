#pragma once

#include <string>
#include <vector>
#include <sstream>
#include <algorithm>
#include <cmath>
#include "../../json.hpp"

namespace TaskVariant {

    struct Input {
        std::vector<int> arr;
    };

    struct Output {
        int next_odd = 0;
    };

    // Проверка условий задачи
    inline std::string validate(const Input& in) {
        if (in.arr.size() < 2) return "Массив должен содержать минимум 2 числа";

        std::vector<int> sorted = in.arr;
        std::sort(sorted.rbegin(), sorted.rend()); // Сортируем по убыванию

        // 1. Проверяем, что общий максимум массива — нечётный
        if (std::abs(sorted[0]) % 2 == 0) {
            return "Максимальное число (" + std::to_string(sorted[0]) + ") является чётным";
        }

        // 2. Ищем следующее по убыванию нечётное число
        for (size_t i = 1; i < sorted.size(); ++i) {
            if (std::abs(sorted[i]) % 2 == 1) {
                return ""; // Нашли! Ошибок нет
            }
        }

        return "В массиве нет второго нечётного числа";
    }

    // Расчёт: возвращаем следующее по убыванию нечётное число
    inline Output calculate(const Input& in) {
        std::vector<int> sorted = in.arr;
        std::sort(sorted.rbegin(), sorted.rend());

        for (size_t i = 1; i < sorted.size(); ++i) {
            if (std::abs(sorted[i]) % 2 == 1) {
                return Output{sorted[i]};
            }
        }
        return Output{0};
    }

    // Разбор JSON вида {"arr":}
    inline Input parse(const std::string& body) {
        Input in;
        size_t l = body.find('[');
        size_t r = body.find(']');
        if (l != std::string::npos && r != std::string::npos && r > l) {
            std::stringstream ss(body.substr(l + 1, r - l - 1));
            std::string item;
            while (std::getline(ss, item, ',')) {
                try {
                    in.arr.push_back(std::stoi(item));
                } catch (...) {}
            }
        }
        return in;
    }

    // Формирование JSON-ответа
    inline std::string to_json(const Output& out) {
        JObj o;
        o.str("result", std::to_string(out.next_odd));
        return o.str();
    }

}
