# Локальный поиск методом Хука — Дживса

Библиотека ищет локальный минимум функции нескольких непрерывных переменных. Для сборки нужен компилятор с поддержкой C++11 или новее.

## 1. Вызовите метод поиска

Скопируйте папку `hooke_jeeves` в корень проекта. Чтобы запустить пример отдельно, сохраните следующий код в `main.cpp` рядом с этой папкой.

```cpp
#include "hooke_jeeves.h"

#include <iostream>

int main()
{
    const auto objective = [](const hooke_jeeves::Point& x) {
        const double dx = x[0] - 1.0;
        const double dy = x[1] + 2.0;
        return dx * dx + dy * dy;
    };

    hooke_jeeves::Options options;
    options.initial_step = 0.5;
    options.tolerance = 1e-6;
    options.max_evaluations = 1000;

    const hooke_jeeves::Point start{0.0, 0.0};
    const hooke_jeeves::Bounds bounds{{-5.0, -5.0}, {5.0, 5.0}};
    const auto result = hooke_jeeves::minimize(objective, start, options, bounds);

    std::cout << "x = (" << result.point[0] << ", " << result.point[1] << ")\n"
              << "f(x) = " << result.value << '\n'
              << "Evaluations: " << result.evaluations << '\n';
}
```

Пример находит точку `(1, -2)` со значением функции `0`.

## 2. Соберите проект

Если у проекта уже есть цель CMake, добавьте эти строки в её `CMakeLists.txt` после объявления цели. Замените `my_target` её именем.

```cmake
add_subdirectory(hooke_jeeves)
target_link_libraries(my_target PRIVATE hooke_jeeves)
```

Для отдельной сборки примера через CMake создайте рядом с `main.cpp` такой `CMakeLists.txt`.

```cmake
cmake_minimum_required(VERSION 3.10)
project(local_search_example LANGUAGES CXX)

add_executable(local_search_example main.cpp)
add_subdirectory(hooke_jeeves)
target_link_libraries(local_search_example PRIVATE hooke_jeeves)
```

```sh
cmake -S . -B build
cmake --build build
./build/local_search_example
```

Для сборки примера напрямую через GCC выполните из корня проекта следующую команду.

```sh
g++ -std=c++11 -Ihooke_jeeves main.cpp hooke_jeeves/hooke_jeeves.cpp -o local_search_example
./local_search_example
```

## 3. Подставьте свою задачу

Целевая функция принимает `const hooke_jeeves::Point&` и возвращает `double`. `Point` — это `std::vector<double>`. Число переменных задаётся размером начальной точки, которую передают в `minimize`. Она должна содержать хотя бы одну координату, и все координаты должны быть конечными.

В `Bounds` первый вектор содержит нижние границы по координатам, второй — верхние. Размеры обоих векторов должны совпадать с размером начальной точки. Начальная точка может лежать на границе. Если границы не нужны, опустите аргумент `bounds`. Для дополнительных ограничений возвращайте `std::numeric_limits<double>::infinity()` в недопустимых точках, подключив `<limits>`.

Результат содержит лучшую найденную точку `point`, значение функции в ней `value` и число вызовов целевой функции `evaluations`. Если поиск не получил ни одного конечного значения, он вернёт исходную точку и `+∞`. Некорректные аргументы приводят к `std::invalid_argument`.

### Настройки поиска

`minimize(objective, start)` использует приведённые ниже значения по умолчанию и ищет без границ.

| Поле `Options` | По умолчанию | Назначение |
| --- | ---: | --- |
| `initial_step` | `0.02` | Начальный пробный шаг в единицах координат. Задайте положительное конечное число. |
| `tolerance` | `0.0001` | Поиск завершается, если при шаге этой величины или меньше улучшения нет. Задайте положительное конечное число. |
| `step_multiplier` | `2.0` | Определяет длину шага по образцу и делитель пробного шага при отсутствии улучшения. Задайте конечное число больше единицы. |
| `max_evaluations` | `100000` | Максимальное число вызовов целевой функции, включая начальную точку. Задайте целое число не меньше единицы. |

Выбирайте `initial_step` с учётом масштаба координат. Для функции с несколькими минимумами результат может зависеть от стартовой точки.

Реализация адаптирована из последовательного метода Globalizer. Условия распространения приведены в файле [LICENSE](LICENSE).
