# Тесты

Набор тестов лежит в каталоге `harness/` и собирается отдельно от корневого
`CMakeLists.txt`: тесты из `tests/` он не затрагивает.

```bash
cd harness && ./check.sh                 # собрать и прогнать все слои снизу вверх
cd harness && ./check.sh L0              # только тесты отдельных функций
cd harness && cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j && ctest --test-dir build --output-on-failure --stop-on-failure
```

143 теста, около трёх секунд. Слой L0 проверяет внутренние функции по одной и
называет сломанную функцию прямо в тексте ошибки — разбор начинать с него.

Подробности, таблица «упал такой-то тест → сломана такая-то функция» и список
известных особенностей кода: [harness/README.md](harness/README.md).
