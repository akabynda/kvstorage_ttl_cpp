# KVStorage (C++20, TTL, sorted scans, GoogleTest)

## Build & run

```bash
cmake -S . -B build
cmake --build build -j
ctest --test-dir build --output-on-failure
````

## Design

* `std::map<std::string, std::shared_ptr<Node>>` — владеет записями и обеспечивает упорядоченную итерацию.
* `std::unordered_map<std::string, std::shared_ptr<Node>>` — O(1) среднее время `get`/`remove` по ключу.
* Мин-куча (`std::priority_queue`) для TTL-записей, с ленивой инвалидцией через `version` и `weak_ptr`.
* Методы чтения пропускают протухшие записи; `removeOneExpiredEntry()` удаляет одну реально истёкшую пару.

## Complexity

Пусть `N` — всего записей, `M` — записей с TTL>0, `K` — число возвращаемых элементов в `getManySorted`.

| Метод                   | Сложность (амортиз.)                             |
| ----------------------- | ------------------------------------------------ |
| `set`                   | O(log N + log M)                                 |
| `remove`                | O(log N)                                         |
| `get`                   | O(1)                                             |
| `getManySorted`         | O(log N + K + S), S — число пропущенных истёкших |
| `removeOneExpiredEntry` | O(log M)                                         |
| Конструктор из набора   | O(E·(log N + log M)), E — элементов во входе     |

## Memory overhead (64-bit, libc++/libstdc++)

Оценка без учёта содержимого ключа/значения:

* `Node` (\~56–64 B): value-string, `time_point`, флаги, версия, итератор.
* `shared_ptr` control block: \~32 B.
* Узел `std::map`: \~72–88 B (включая копию key как `std::string` + `shared_ptr`).
* Узел `std::unordered_map`: \~48–56 B (вторая копия key как `std::string` + `shared_ptr`).

**Итого:** ≈ 240 B на запись + вторая копия буфера ключа (`|key|` байт).
Для записей с TTL — дополнительно \~32 B в куче (`ExpItem`).
