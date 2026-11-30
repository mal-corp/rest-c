// Модуль планирования производственной программы.
// Курсовая работа по дисциплине «Программирование», язык C++ (стандарт C++11 и выше).
//
// Программа считывает перечень выпускаемых изделий (спрос, обязательный минимум,
// прибыль с единицы, удельные затраты трёх ресурсов) и доступные мощности предприятия,
// затем строит производственную программу одной из трёх стратегий либо сравнивает их.
//
// Запуск:  proizvodstvo            - обычный диалог;
//          proizvodstvo --echo     - то же, но введённые строки дублируются в вывод
//                                    (удобно при работе с перенаправленным вводом).

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

using namespace std;

// ---------------------------------------------------------------- константы задачи
const int MAX_PRODUCTS = 20;               // наибольшее число изделий
const int RES_COUNT = 3;                   // число видов ресурсов
const size_t MAX_NAME_BYTES = 40;          // наибольшая длина названия изделия, байт
const long long MAX_UNITS = 1000000;       // наибольший спрос на изделие, шт.
const double MAX_COEF = 1000000.0;         // наибольшее удельное значение (затраты, прибыль)
const double MAX_CAPACITY = 1.0e9;         // наибольшая мощность ресурса
const int MAX_ATTEMPTS = 10;               // число неверных вводов подряд до остановки
const double EPS = 1e-9;                   // допуск при сравнении вещественных чисел

const char* const RES_NAMES[RES_COUNT] = {"Трудозатраты, чел.-ч", "Станочное время, ст.-ч",
                                          "Материал, кг"};
const char* const STRATEGY_NAMES[4] = {"", "Приоритет по удельной прибыли",
                                       "Приоритет по прибыли на единицу ресурсов",
                                       "Пропорционально спросу"};

// ---------------------------------------------------------------- типы данных
struct Product {
    string name;                // название
    long long demand;           // спрос (верхняя граница выпуска), шт.
    long long minimum;          // обязательный минимум выпуска, шт.
    double profit;              // прибыль с единицы, руб.
    double need[RES_COUNT];     // расход каждого ресурса на единицу изделия
};

struct Plan {
    vector<long long> qty;      // планируемый выпуск каждого изделия, шт.
    double used[RES_COUNT];     // израсходовано ресурсов
    double profit;              // суммарная прибыль, руб.
};

bool g_echo = false;            // дублировать ли введённые строки в вывод

// ---------------------------------------------------------------- служебные функции
// Убирает пробельные символы по краям строки.
bool isBlank(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

string trim(const string& s) {
    size_t b = 0, e = s.size();
    while (b < e && isBlank(s[b])) b++;
    while (e > b && isBlank(s[e - 1])) e--;
    return s.substr(b, e - b);
}

// Число символов в строке UTF-8 (для ровного выравнивания таблиц с кириллицей).
int textLength(const string& s) {
    int n = 0;
    for (size_t i = 0; i < s.size(); i++)
        if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) n++;
    return n;
}

// Ячейка таблицы заданной ширины: выравнивание по левому или правому краю.
string cell(const string& s, int width, bool left) {
    int pad = width - textLength(s);
    if (pad <= 0) return s;
    return left ? s + string(pad, ' ') : string(pad, ' ') + s;
}

// Вещественное число в строку с заданным числом знаков после запятой.
string fmt(double v, int prec) {
    ostringstream os;
    os << fixed << setprecision(prec) << v;
    return os.str();
}

#ifdef _WIN32
// Чтение строки из консоли Windows в UTF-8. Обычный cin при вводе кириллицы
// в консоли возвращает нулевые байты, поэтому используется ReadConsoleW.
// Возвращает: 1 - строка прочитана, 0 - конец ввода, -1 - ввод не из консоли.
int readConsoleLine(string& line) {
    HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode = 0;
    if (h == INVALID_HANDLE_VALUE || !GetConsoleMode(h, &mode)) return -1;
    wstring w;
    wchar_t buf[256];
    while (true) {
        DWORD n = 0;
        if (!ReadConsoleW(h, buf, 256, &n, NULL) || n == 0) return 0;
        for (DWORD i = 0; i < n; i++)
            if (w.size() < 4096) w.push_back(buf[i]);   // лишнее отбрасываем
        if (buf[n - 1] == L'\n') break;
    }
    if (!w.empty() && w[0] == 0x1A) return 0;           // Ctrl+Z - конец ввода
    while (!w.empty() && (w.back() == L'\n' || w.back() == L'\r')) w.pop_back();
    line.clear();
    if (!w.empty()) {
        int size = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), NULL, 0,
                                       NULL, NULL);
        if (size > 0) {
            line.resize(static_cast<size_t>(size));
            WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), &line[0], size,
                                NULL, NULL);
        }
    }
    return 1;
}
#endif

// Читает строку со стандартного ввода. Возвращает false при конце ввода.
bool readLine(string& line) {
#ifdef _WIN32
    int status = readConsoleLine(line);
    if (status == 0) return false;
    if (status < 0 && !getline(cin, line)) return false;
#else
    if (!getline(cin, line)) return false;
#endif
    if (g_echo) cout << line << "\n";
    return true;
}

// Ввод целого числа из диапазона [lo, hi] с повторным запросом при ошибке.
bool readInteger(const string& prompt, long long lo, long long hi, long long& out) {
    for (int attempt = 0; attempt < MAX_ATTEMPTS; attempt++) {
        cout << prompt << flush;
        string line;
        if (!readLine(line)) return false;
        line = trim(line);
        bool ok = !line.empty() && line.size() <= 18;
        size_t start = (ok && (line[0] == '-' || line[0] == '+')) ? 1 : 0;
        if (ok && start == line.size()) ok = false;
        for (size_t i = start; ok && i < line.size(); i++)
            if (line[i] < '0' || line[i] > '9') ok = false;
        if (ok) {
            long long v = stoll(line);   // длина ограничена, исключения невозможны
            if (v >= lo && v <= hi) {
                out = v;
                return true;
            }
        }
        cout << "  Ошибка: нужно целое число от " << lo << " до " << hi << ".\n";
    }
    cout << "Слишком много неверных попыток ввода.\n";
    return false;
}

// Ввод вещественного числа из диапазона [lo, hi]. Допускается запятая как разделитель.
bool readNumber(const string& prompt, double lo, double hi, double& out) {
    for (int attempt = 0; attempt < MAX_ATTEMPTS; attempt++) {
        cout << prompt << flush;
        string line;
        if (!readLine(line)) return false;
        line = trim(line);
        bool ok = !line.empty() && line.size() <= 30;
        for (size_t i = 0; ok && i < line.size(); i++) {
            char c = line[i];
            if (c == ',') line[i] = '.';
            else if (!((c >= '0' && c <= '9') || c == '.' || c == '-' || c == '+' ||
                       c == 'e' || c == 'E'))
                ok = false;
        }
        if (ok) {
            try {
                size_t pos = 0;
                double v = stod(line, &pos);
                if (pos == line.size() && isfinite(v) && v >= lo && v <= hi) {
                    out = v;
                    return true;
                }
            } catch (...) {
                // нечисловая запись или переполнение - сообщим об ошибке ниже
            }
        }
        cout << "  Ошибка: нужно число от " << fmt(lo, 0) << " до " << fmt(hi, 0) << ".\n";
    }
    cout << "Слишком много неверных попыток ввода.\n";
    return false;
}

// Ввод названия изделия: непустое, не длиннее MAX_NAME_BYTES, без управляющих символов,
// не совпадающее с уже введёнными названиями.
bool readName(const string& prompt, const vector<Product>& done, string& out) {
    for (int attempt = 0; attempt < MAX_ATTEMPTS; attempt++) {
        cout << prompt << flush;
        string line;
        if (!readLine(line)) return false;
        line = trim(line);
        string reason;
        if (line.empty()) reason = "название не может быть пустым";
        else if (line.size() > MAX_NAME_BYTES) reason = "название слишком длинное";
        else {
            for (size_t i = 0; i < line.size(); i++) {
                unsigned char c = static_cast<unsigned char>(line[i]);
                if (c < 32 || c == 127) { reason = "недопустимые символы"; break; }
            }
            for (size_t i = 0; reason.empty() && i < done.size(); i++)
                if (done[i].name == line) reason = "такое изделие уже введено";
        }
        if (reason.empty()) {
            out = line;
            return true;
        }
        cout << "  Ошибка: " << reason << ".\n";
    }
    cout << "Слишком много неверных попыток ввода.\n";
    return false;
}

// ---------------------------------------------------------------- ввод исходных данных
bool inputData(vector<Product>& products, double capacity[]) {
    long long n = 0;
    string askCount = "Число видов изделий (1-" + to_string(MAX_PRODUCTS) + "): ";
    if (!readInteger(askCount, 1, MAX_PRODUCTS, n)) return false;
    for (long long i = 0; i < n; i++) {
        Product p;
        cout << "--- Изделие " << (i + 1) << " из " << n << " ---\n";
        if (!readName("Название: ", products, p.name)) return false;
        if (!readInteger("Спрос, шт. (1-" + to_string(MAX_UNITS) + "): ", 1, MAX_UNITS, p.demand))
            return false;
        if (!readInteger("Обязательный минимум выпуска, шт. (0-" + to_string(p.demand) + "): ", 0,
                         p.demand, p.minimum))
            return false;
        if (!readNumber("Прибыль с единицы, руб. (от -1000000 до 1000000): ", -MAX_COEF, MAX_COEF,
                        p.profit))
            return false;
        for (int r = 0; r < RES_COUNT; r++)
            if (!readNumber(string("Расход на единицу, ") + RES_NAMES[r] + " (0-1000000): ", 0,
                            MAX_COEF, p.need[r]))
                return false;
        products.push_back(p);
    }
    cout << "--- Мощности предприятия на плановый период ---\n";
    for (int r = 0; r < RES_COUNT; r++)
        if (!readNumber(string("Доступно, ") + RES_NAMES[r] + " (0-1000000000): ", 0, MAX_CAPACITY,
                        capacity[r]))
            return false;
    return true;
}

// ---------------------------------------------------------------- расчёт плана
// Наибольшее число дополнительных единиц изделия, которое можно выпустить
// при остатках ресурсов rem[] и с учётом уже запланированного количества.
long long maxUnits(const Product& p, long long already, const double rem[]) {
    long long room = p.demand - already;
    if (room <= 0) return 0;
    double limit = static_cast<double>(room);
    for (int r = 0; r < RES_COUNT; r++) {
        if (p.need[r] > 0) {
            double k = rem[r] / p.need[r];
            if (k < 0) k = 0;
            k = floor(k + EPS);
            if (k < limit) limit = k;
        }
    }
    return static_cast<long long>(limit);   // limit <= room <= MAX_UNITS
}

// Добавляет q единиц изделия в план и списывает ресурсы.
void addUnits(const Product& p, long long q, long long& qty, double rem[]) {
    qty += q;
    for (int r = 0; r < RES_COUNT; r++) {
        rem[r] -= static_cast<double>(q) * p.need[r];
        if (rem[r] < 0) rem[r] = 0;         // убираем погрешность округления
    }
}

// Изделия в порядке убывания удельной прибыли.
vector<int> orderByProfit(const vector<Product>& pr) {
    vector<int> idx(pr.size());
    for (size_t i = 0; i < idx.size(); i++) idx[i] = static_cast<int>(i);
    stable_sort(idx.begin(), idx.end(),
                [&pr](int a, int b) { return pr[a].profit > pr[b].profit; });
    return idx;
}

// Изделия в порядке убывания прибыли на единицу «взвешенных» ресурсов.
vector<int> orderByEfficiency(const vector<Product>& pr, const double rem[]) {
    vector<double> key(pr.size());
    for (size_t i = 0; i < pr.size(); i++) {
        double load = 0;
        for (int r = 0; r < RES_COUNT && load < 1e300; r++) {
            if (pr[i].need[r] > 0) load += (rem[r] > 0) ? pr[i].need[r] / rem[r] : 1e300;
        }
        key[i] = (load <= 0) ? 1e300 : pr[i].profit / load;
    }
    vector<int> idx(pr.size());
    for (size_t i = 0; i < idx.size(); i++) idx[i] = static_cast<int>(i);
    stable_sort(idx.begin(), idx.end(), [&key](int a, int b) { return key[a] > key[b]; });
    return idx;
}

// Выпуск по очереди: каждое прибыльное изделие - в максимально возможном объёме.
void fillByOrder(const vector<Product>& pr, const vector<int>& order, vector<long long>& qty,
                 double rem[]) {
    for (size_t k = 0; k < order.size(); k++) {
        int i = order[k];
        if (pr[i].profit <= 0) continue;     // убыточные изделия сверх минимума не планируем
        long long q = maxUnits(pr[i], qty[i], rem);
        addUnits(pr[i], q, qty[i], rem);
    }
}

// Пересчёт расхода ресурсов и прибыли по готовому плану.
void evaluate(const vector<Product>& pr, Plan& plan) {
    plan.profit = 0;
    for (int r = 0; r < RES_COUNT; r++) plan.used[r] = 0;
    for (size_t i = 0; i < pr.size(); i++) {
        plan.profit += static_cast<double>(plan.qty[i]) * pr[i].profit;
        for (int r = 0; r < RES_COUNT; r++)
            plan.used[r] += static_cast<double>(plan.qty[i]) * pr[i].need[r];
    }
}

// Этап 1: закладывает обязательный минимум. Возвращает номер ресурса, которого
// не хватает на минимум, либо -1, если минимум выполним.
int applyMinimums(const vector<Product>& pr, const double cap[], vector<long long>& qty,
                  double rem[]) {
    qty.assign(pr.size(), 0);
    for (int r = 0; r < RES_COUNT; r++) rem[r] = cap[r];
    for (size_t i = 0; i < pr.size(); i++) {
        qty[i] = pr[i].minimum;
        for (int r = 0; r < RES_COUNT; r++)
            rem[r] -= static_cast<double>(pr[i].minimum) * pr[i].need[r];
    }
    for (int r = 0; r < RES_COUNT; r++)
        if (rem[r] < -EPS * max(1.0, cap[r])) return r;
    for (int r = 0; r < RES_COUNT; r++)
        if (rem[r] < 0) rem[r] = 0;
    return -1;
}

// Строит план выбранной стратегии (1, 2 или 3). Минимум должен быть выполним.
Plan buildPlan(const vector<Product>& pr, const double cap[], int strategy) {
    Plan plan;
    double rem[RES_COUNT];
    applyMinimums(pr, cap, plan.qty, rem);

    switch (strategy) {
        case 1:
            fillByOrder(pr, orderByProfit(pr), plan.qty, rem);
            break;
        case 2:
            fillByOrder(pr, orderByEfficiency(pr, rem), plan.qty, rem);
            break;
        case 3: {
            // общий коэффициент выполнения оставшегося спроса
            double k = 1.0;
            for (int r = 0; r < RES_COUNT; r++) {
                double want = 0;
                for (size_t i = 0; i < pr.size(); i++)
                    if (pr[i].profit > 0)
                        want += static_cast<double>(pr[i].demand - pr[i].minimum) * pr[i].need[r];
                if (want > 0 && rem[r] < want) k = min(k, rem[r] / want);
            }
            for (size_t i = 0; i < pr.size(); i++) {
                if (pr[i].profit <= 0) continue;
                long long extra = pr[i].demand - pr[i].minimum;
                long long q = static_cast<long long>(floor(static_cast<double>(extra) * k + EPS));
                q = min(q, maxUnits(pr[i], plan.qty[i], rem));
                addUnits(pr[i], q, plan.qty[i], rem);
            }
            fillByOrder(pr, orderByProfit(pr), plan.qty, rem);   // добираем остатки
            break;
        }
    }
    evaluate(pr, plan);
    return plan;
}

// ---------------------------------------------------------------- вывод результатов
void printPlan(const vector<Product>& pr, const double cap[], const Plan& plan, int strategy) {
    int w = 7;
    for (size_t i = 0; i < pr.size(); i++) w = max(w, textLength(pr[i].name));

    cout << "\n=== План: " << STRATEGY_NAMES[strategy] << " ===\n";
    cout << cell("№", 3, false) << "  " << cell("Изделие", w, true) << "  "
         << cell("Спрос", 8, false) << "  " << cell("Минимум", 8, false) << "  "
         << cell("План", 8, false) << "  " << cell("Спрос, %", 9, false) << "  "
         << cell("Прибыль, руб.", 16, false) << "\n";
    size_t lineLen = static_cast<size_t>(3 + w + 8 + 8 + 8 + 9 + 16 + 2 * 6);
    cout << string(lineLen, '-') << "\n";
    long long total = 0;
    bool allMet = true;
    bool hasLoss = false;
    for (size_t i = 0; i < pr.size(); i++) {
        double pct = 100.0 * static_cast<double>(plan.qty[i]) / static_cast<double>(pr[i].demand);
        if (plan.qty[i] < pr[i].demand) allMet = false;
        if (pr[i].profit <= 0) hasLoss = true;
        total += plan.qty[i];
        cout << cell(to_string(i + 1), 3, false) << "  " << cell(pr[i].name, w, true) << "  "
             << cell(to_string(pr[i].demand), 8, false) << "  "
             << cell(to_string(pr[i].minimum), 8, false) << "  "
             << cell(to_string(plan.qty[i]), 8, false) << "  " << cell(fmt(pct, 1), 9, false)
             << "  " << cell(fmt(static_cast<double>(plan.qty[i]) * pr[i].profit, 2), 16, false)
             << "\n";
    }
    cout << "Всего выпуск: " << total << " шт.; суммарная прибыль: " << fmt(plan.profit, 2)
         << " руб.\n";

    cout << "\nИспользование ресурсов:\n";
    double rem[RES_COUNT];
    for (int r = 0; r < RES_COUNT; r++) {
        rem[r] = max(0.0, cap[r] - plan.used[r]);
        double load = (cap[r] > 0) ? 100.0 * plan.used[r] / cap[r] : 0.0;
        cout << "  " << cell(RES_NAMES[r], 24, true) << cell(fmt(plan.used[r], 2), 16, false)
             << " из " << cell(fmt(cap[r], 2), 16, false) << "  (" << fmt(load, 1) << " %)\n";
    }

    // Заключение: какой ресурс не позволяет выпустить ещё хотя бы одну единицу?
    if (allMet) {
        cout << "\nСпрос удовлетворён полностью.\n";
    } else {
        cout << "\nСпрос удовлетворён не полностью. Ограничивающие ресурсы:";
        bool any = false;
        for (int r = 0; r < RES_COUNT; r++) {
            bool blocks = false;
            for (size_t i = 0; i < pr.size(); i++)
                if (pr[i].profit > 0 && plan.qty[i] < pr[i].demand && pr[i].need[r] > 0 &&
                    rem[r] / pr[i].need[r] < 1.0 - EPS)
                    blocks = true;
            if (blocks) {
                cout << (any ? ", " : " ") << RES_NAMES[r];
                any = true;
            }
        }
        if (!any) cout << " нет (остаток спроса - по убыточным изделиям)";
        cout << ".\n";
    }
    if (hasLoss)
        cout << "Примечание: изделия с прибылью не выше нуля выпускаются только в объёме "
                "обязательного минимума.\n";
}

void printComparison(const vector<Product>& pr, const double cap[]) {
    cout << "\n=== Сравнение стратегий ===\n";
    int best = 1;
    double bestProfit = 0;
    for (int s = 1; s <= 3; s++) {
        Plan plan = buildPlan(pr, cap, s);
        long long total = 0;
        for (size_t i = 0; i < plan.qty.size(); i++) total += plan.qty[i];
        cout << s << ". " << cell(STRATEGY_NAMES[s], 42, true) << " выпуск "
             << cell(to_string(total), 8, false) << " шт., прибыль "
             << cell(fmt(plan.profit, 2), 16, false) << " руб.\n";
        if (s == 1 || plan.profit > bestProfit + EPS) {
            best = s;
            bestProfit = plan.profit;
        }
    }
    cout << "Наибольшая прибыль у стратегии " << best << " (" << STRATEGY_NAMES[best] << ").\n";
}

void printMenu() {
    cout << "\nМеню:\n"
            "  1 - приоритет по удельной прибыли\n"
            "  2 - приоритет по прибыли на единицу ресурсов\n"
            "  3 - пропорционально спросу\n"
            "  4 - сравнить все стратегии\n"
            "  0 - выход\n";
}

// ---------------------------------------------------------------- главная функция
int main(int argc, char* argv[]) {
#ifdef _WIN32
    SetConsoleOutputCP(65001);
    SetConsoleCP(65001);
#endif
    for (int i = 1; i < argc; i++) {
        if (string(argv[i]) == "--echo") {
            g_echo = true;
        } else {
            cout << "Использование: " << argv[0] << " [--echo]\n";
            return 1;
        }
    }

    cout << "Модуль планирования производственной программы\n\n";
    vector<Product> products;
    double capacity[RES_COUNT] = {0, 0, 0};
    if (!inputData(products, capacity)) {
        cout << "\nВвод данных прерван. Работа завершена.\n";
        return 1;
    }

    // Проверка выполнимости обязательного минимума.
    vector<long long> probe;
    double rem[RES_COUNT];
    int lacking = applyMinimums(products, capacity, probe, rem);
    if (lacking >= 0) {
        cout << "\nОшибка: обязательный минимум выпуска невыполним, не хватает ресурса «"
             << RES_NAMES[lacking] << "».\nУвеличьте мощности или уменьшите минимум.\n";
        return 3;
    }

    int badChoices = 0;
    while (true) {
        printMenu();
        long long choice = -1;
        string line;
        cout << "Ваш выбор: " << flush;
        if (!readLine(line)) {
            cout << "\nКонец ввода. Работа завершена.\n";
            return 0;
        }
        line = trim(line);
        if (line.size() == 1 && line[0] >= '0' && line[0] <= '4') choice = line[0] - '0';

        switch (choice) {
            case 1:
            case 2:
            case 3:
                badChoices = 0;
                {
                    int strategy = static_cast<int>(choice);
                    Plan plan = buildPlan(products, capacity, strategy);
                    printPlan(products, capacity, plan, strategy);
                }
                break;
            case 4:
                badChoices = 0;
                printComparison(products, capacity);
                break;
            case 0:
                cout << "Работа завершена.\n";
                return 0;
            default:
                cout << "Нет такого пункта меню. Введите число от 0 до 4.\n";
                if (++badChoices >= MAX_ATTEMPTS) {
                    cout << "Слишком много неверных попыток. Работа завершена.\n";
                    return 2;
                }
        }
    }
}
