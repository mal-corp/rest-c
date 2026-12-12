#!/usr/bin/env bash
# HTTP-проверка модуля варианта 25 (вывод: ID|описание|код|ответ)
A=http://localhost:8080/api/v1.1
J='Content-Type: application/json'
tok() { curl -s -X POST $A/auth/login -H "$J" -d "{\"username\":\"$1\",\"password\":\"$2\"}" | sed -n 's/.*"token":"\([^"]*\)".*/\1/p'; }
US=$(tok user1 user1); AD=$(tok admin1 admin1)
body() { echo "{\"estimated_development_hours\":$1,\"internal_developer_hourly_rate\":$2,\"internal_management_overhead_percentage\":$3,\"agency_fixed_quote\":$4,\"annual_maintenance_by_agency\":$5}"; }
calc() { # id desc body [token]
  local t="${4-$US}" out
  if [ -n "$t" ]; then out=$(curl -s -w '\n%{http_code}' -X POST $A/works/calc-individual -H "$J" -H "Authorization: Bearer $t" -d "$3")
  else out=$(curl -s -w '\n%{http_code}' -X POST $A/works/calc-individual -H "$J" -d "$3"); fi
  echo "$1|$2|$(echo "$out" | tail -n1)|$(echo "$out" | sed '$d')"
}
calc K1 "Контрольный пример: цены равны"              "$(body 500 40.0 20 22000 2000)"
calc K2 "Небольшой сайт: 120 ч, 1500, 30 %"            "$(body 120 1500 30 350000 60000)"
calc K3 "CRM: 2400 ч, 2200, 45 %, студия 6,9 млн"      "$(body 2400 2200 45 6900000 900000)"
calc K4 "Другой порядок полей и пробелы"              '{ "annual_maintenance_by_agency" : 2000 , "agency_fixed_quote" : 22000, "internal_management_overhead_percentage":20, "internal_developer_hourly_rate":40.0, "estimated_development_hours":500 }'
calc B1 "Нижние границы: 10 ч, 0 %, поддержка 0"      "$(body 10 50 0 1000 0)"
calc B2 "Верхние границы: 10000 ч, 150 %, 1e9"        "$(body 10000 1e9 150 1e9 1e9)"
calc B3 "estimated_development_hours = 9.99"          "$(body 9.99 40 20 22000 2000)"
calc B4 "estimated_development_hours = 10000.01"      "$(body 10000.01 40 20 22000 2000)"
calc B5 "internal_management_overhead_percentage = 150.01" "$(body 500 40 150.01 22000 2000)"
calc B6 "Разница в одну копейку"                      "$(body 100 30 0 2999.99 0.02)"
calc B7 "internal_developer_hourly_rate = 0"          "$(body 500 0 20 22000 2000)"
calc B8 "agency_fixed_quote = 0"                      "$(body 500 40 20 0 2000)"
calc B9 "annual_maintenance_by_agency = -0.01"        "$(body 500 40 20 22000 -0.01)"
calc N1 "Отрицательные часы"                          "$(body -500 40 20 22000 2000)"
calc N2 "Отрицательные накладные"                     "$(body 500 40 -5 22000 2000)"
calc N3 "Текст вместо числа"                          "$(body '"500"' 40 20 22000 2000)"
calc N4 "null"                                        "$(body 500 null 20 22000 2000)"
calc N5 "Мусор после числа: 500h"                     "$(body 500h 40 20 22000 2000)"
calc N6 "Переполнение 1e400"                          "$(body 500 1e400 20 22000 2000)"
calc N7 "Нет поля annual_maintenance_by_agency"       '{"estimated_development_hours":500,"internal_developer_hourly_rate":40,"internal_management_overhead_percentage":20,"agency_fixed_quote":22000}'
calc N8 "Пустой объект {}"                            '{}'
calc N9 "Не JSON: hello"                              'hello'
calc N10 "Ключ повторяется дважды"                     '{"estimated_development_hours":500,"estimated_development_hours":600,"internal_developer_hourly_rate":40,"internal_management_overhead_percentage":20,"agency_fixed_quote":22000,"annual_maintenance_by_agency":2000}'
calc A1 "Без токена"                                  "$(body 500 40.0 20 22000 2000)" ""
calc A2 "Поддельный токен"                            "$(body 500 40.0 20 22000 2000)" "TKfake"
