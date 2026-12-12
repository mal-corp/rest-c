#!/usr/bin/env bash
# Проверка модуля варианта 19 через HTTP. Формат строки: ID|описание|код|тело
A=http://localhost:8080/api/v1.1
J='Content-Type: application/json'
tok() { curl -s -X POST $A/auth/login -H "$J" -d "{\"username\":\"$1\",\"password\":\"$2\"}" | sed -n 's/.*"token":"\([^"]*\)".*/\1/p'; }
US=$(tok user1 user1); AD=$(tok admin1 admin1)
body() { echo "{\"hourly_operational_revenue\":$1,\"downtime_duration_hours\":$2,\"sla_penalty_per_hour\":$3,\"data_recovery_flat_fee\":$4}"; }
calc() { # id desc body [token]
  local t="${4-$US}" out
  if [ -n "$t" ]; then out=$(curl -s -w '\n%{http_code}' -X POST $A/works/calc-individual -H "$J" -H "Authorization: Bearer $t" -d "$3")
  else out=$(curl -s -w '\n%{http_code}' -X POST $A/works/calc-individual -H "$J" -d "$3"); fi
  echo "$1|$2|$(echo "$out" | tail -n1)|$(echo "$out" | sed '$d')"
}
calc K1 "Контрольный пример варианта"                 "$(body 2000.0 4.5 500.0 3000.0)"
calc K2 "Без SLA и восстановления: 1200, 2.5 ч"        "$(body 1200 2.5 0 0)"
calc K3 "Сбой ЦОД: 85000, 36 ч, 12000, 450000"         "$(body 85000 36 12000 450000)"
calc K4 "Другой порядок полей и пробелы"              '{ "data_recovery_flat_fee" : 3000.0 , "sla_penalty_per_hour" : 500, "downtime_duration_hours":4.5, "hourly_operational_revenue":2000.0 }'
calc B1 "Нижние границы: T = 0.01, штраф и сбор 0"     "$(body 100 0.01 0 0)"
calc B2 "Верхние границы: T = 720, суммы 1e10"         "$(body 1e10 720 1e10 1e10)"
calc B3 "downtime_duration_hours = 0.0099"            "$(body 2000 0.0099 500 3000)"
calc B4 "downtime_duration_hours = 720.01"            "$(body 2000 720.01 500 3000)"
calc B5 "hourly_operational_revenue = 0"              "$(body 0 4.5 500 3000)"
calc B6 "hourly_operational_revenue = 0.01"           "$(body 0.01 4.5 500 3000)"
calc B7 "sla_penalty_per_hour = -0.01"                "$(body 2000 4.5 -0.01 3000)"
calc B8 "data_recovery_flat_fee = -0.01"              "$(body 2000 4.5 500 -0.01)"
calc B9 "hourly_operational_revenue = 2e10"           "$(body 2e10 4.5 500 3000)"
calc N1 "Отрицательная выручка"                       "$(body -2000 4.5 500 3000)"
calc N2 "Отрицательный простой"                       "$(body 2000 -4.5 500 3000)"
calc N3 "Текст вместо числа"                          "$(body 2000 '"4.5"' 500 3000)"
calc N4 "null"                                        "$(body 2000 4.5 null 3000)"
calc N5 "Мусор после числа: 4.5h"                     "$(body 2000 4.5h 500 3000)"
calc N6 "Переполнение 1e400"                          "$(body 1e400 4.5 500 3000)"
calc N7 "Нет поля data_recovery_flat_fee"             '{"hourly_operational_revenue":2000,"downtime_duration_hours":4.5,"sla_penalty_per_hour":500}'
calc N8 "Пустой объект {}"                            '{}'
calc N9 "Не JSON: hello"                              'hello'
calc A1 "Без токена"                                  "$(body 2000.0 4.5 500.0 3000.0)" ""
calc A2 "Поддельный токен"                            "$(body 2000.0 4.5 500.0 3000.0)" "TKfake"
