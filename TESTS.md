# Тесты

```bash
cd harness && ./check.sh          # собрать и прогнать все слои снизу вверх
cd harness && ./check.sh L0       # только тесты отдельных функций
cd harness && cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j && ctest --test-dir build --output-on-failure --stop-on-failure
```

Подробности: [harness/README.md](harness/README.md).
