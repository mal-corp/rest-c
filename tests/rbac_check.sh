#!/usr/bin/env bash
# Проверка эндпоинтов и RBAC. Выводит: №, запрос, ожидание по ТЗ, факт.
H=http://localhost:8080
A=$H/api/v1.1
J='Content-Type: application/json'

tok() { curl -s -X POST $A/auth/login -H "$J" -d "{\"username\":\"$1\",\"password\":\"$2\"}" | sed -n 's/.*"token":"\([^"]*\)".*/\1/p'; }
req() { # $1 №  $2 описание  $3 ожидание  $4.. curl args
  local n="$1" d="$2" e="$3"; shift 3
  local out code body
  out=$(curl -s -w '\n%{http_code}' "$@")
  code=$(echo "$out" | tail -n1); body=$(echo "$out" | sed '$d' | head -c 110)
  printf '%-3s %-44s exp=%-4s got=%s  %s\n' "$n" "$d" "$e" "$code" "$body"
}

OW=$(tok owner1 owner1); AD=$(tok admin1 admin1); US=$(tok user1 user1)
curl -s -X POST $A/auth/register -H "$J" -d '{"username":"bob","password":"bob12345"}' >/dev/null
curl -s -X POST $A/auth/register -H "$J" -d '{"username":"admin2","password":"admin2"}' >/dev/null
# подготовка: второй администратор (через API роль не назначить — только в БД)
python3 -c "import sqlite3; c=sqlite3.connect('${DB:-data/rest.db}'); c.execute(\"UPDATE users SET role='admin' WHERE username='admin2'\"); c.commit()"

req 1  "GET /health"                               200 $H/health
req 2  "POST /auth/register (new user alice)"      "2xx" -X POST $A/auth/register -H "$J" -d '{"username":"alice","password":"secret123"}'
req 3  "POST /auth/register (duplicate alice)"     409 -X POST $A/auth/register -H "$J" -d '{"username":"alice","password":"secret123"}'
req 4  "POST /auth/register (short password)"      400 -X POST $A/auth/register -H "$J" -d '{"username":"x1","password":"12"}'
req 5  "POST /auth/login (wrong password)"         401 -X POST $A/auth/login -H "$J" -d '{"username":"user1","password":"bad"}'
req 6  "GET /auth/profile (user1)"                 200 $A/auth/profile -H "Authorization: Bearer $US"
req 7  "GET /auth/profile (no token)"              401 $A/auth/profile
req 8  "GET /auth/profile (fake token)"            401 $A/auth/profile -H "Authorization: Bearer TKfake"
req 9  "GET /auth/users (no token)"                401 $A/auth/users
req 10 "GET /auth/users (user1)"                   403 $A/auth/users -H "Authorization: Bearer $US"
req 11 "GET /auth/users (admin1)"                  200 $A/auth/users -H "Authorization: Bearer $AD"
req 12 "PUT password admin1 by user1"              403 -X PUT $A/auth/users/password -H "$J" -H "Authorization: Bearer $US" -d '{"username":"admin1","new_password":"hack1234"}'
req 13 "PUT password owner1 by admin1"             403 -X PUT $A/auth/users/password -H "$J" -H "Authorization: Bearer $AD" -d '{"username":"owner1","new_password":"hack1234"}'
req 14 "PUT password ghost by admin1"              404 -X PUT $A/auth/users/password -H "$J" -H "Authorization: Bearer $AD" -d '{"username":"ghost","new_password":"newpass1"}'
req 15 "PUT password bob by admin1"                200 -X PUT $A/auth/users/password -H "$J" -H "Authorization: Bearer $AD" -d '{"username":"bob","new_password":"bob54321"}'
req 16 "GET /admin/stats (no token)"               401 $A/admin/stats
req 17 "GET /admin/stats (user1)"                  403 $A/admin/stats -H "Authorization: Bearer $US"
req 18 "GET /admin/stats (admin1)"                 200 $A/admin/stats -H "Authorization: Bearer $AD"
req 19 "GET /admin/run-tests (user1)"              403 $A/admin/run-tests -H "Authorization: Bearer $US"
req 20 "GET /admin/run-tests (admin1)"             200 $A/admin/run-tests -H "Authorization: Bearer $AD"
req 21 "POST /works/calc [15,25,35,7,7]"           200 -X POST $A/works/calc -H "$J" -H "Authorization: Bearer $US" -d '{"data":[15,25,35,7,7]}'
req 22 "POST /works/calc (empty array)"            400 -X POST $A/works/calc -H "$J" -H "Authorization: Bearer $US" -d '{"data":[]}'
req 23 "GET /history?limit=-1 (rows returned)"     "<=20" $A/history?limit=-1
req 24 "DELETE admin2 by admin1"                   403 -X DELETE $A/auth/users -H "$J" -H "Authorization: Bearer $AD" -d '{"username":"admin2"}'
req 25 "DELETE owner1 by owner1"                   400 -X DELETE $A/auth/users -H "$J" -H "Authorization: Bearer $OW" -d '{"username":"owner1"}'
req 26 "DELETE bob by admin1"                      200 -X DELETE $A/auth/users -H "$J" -H "Authorization: Bearer $AD" -d '{"username":"bob"}'
req 27 "GET /counters"                             200 $A/counters
req 28 "POST /auth/logout (user1)"                 200 -X POST $A/auth/logout -H "Authorization: Bearer $US"
req 29 "GET /auth/profile after logout"            401 $A/auth/profile -H "Authorization: Bearer $US"
echo "rows in /history?limit=-1: $(curl -s "$A/history?limit=-1" | grep -o '"id"' | wc -l)"
echo "logs datetime sample: $(curl -s $A/admin/stats -H "Authorization: Bearer $AD" | head -c 120)"
