# AutoFleet

A self-balancing search tree in C++17, used to keep track of a fleet of self-driving cars. Every car is found by
its number plate. One setting, `k`, switches between two versions of the tree, and the project compares them:

- **AVL tree (k = 1):** rotates as soon as one side is two levels deeper than the other.
- **Relaxed k-AVL tree (k = 4):** lets one side get up to four levels deeper, so it rotates less.

## Who made what

I wrote the tree, in `AVLTree.cpp`: insert, remove, find, update, the rotations and the counters.
Everything around it was made with AI, which the assignment allowed and recommended.

| File | What it does | Made by |
| --- | --- | --- |
| `AVLTree.cpp` | Both versions of the tree, and counters for every step | Aviv |
| `AVLTree.h` | The outline of the tree class | AI |
| `AutoFleetRegistry.h`, `AutoFleetRegistry.cpp` | Wraps the tree and times every operation | AI |
| `main.cpp` | Command line, benchmark mode, and a small local web server | AI |
| `dashboard.html` | Draws both trees and compares their numbers in the browser | AI |
| `tests`, `scripts` | The benchmark workloads and the script that made them | AI |
| `docs/part_c_results.md` | The benchmark results, with an analysis | AI |

The tree code uses no standard containers. All links are raw pointers, so every pointer change can be counted.

## Run it

You need CMake and a C++17 compiler.

```
cmake -S . -B build
cmake --build build
```

Then start the program from this folder and open http://127.0.0.1:8080 in a browser. With most compilers on Linux
and macOS that is `./build/wet_01`. On Windows, look for `wet_01.exe` inside `build`.

Commands look like this:

```
INSERT 882140 IDLE
FIND 882140
UPDATE_STATUS 882140 CHARGING
REMOVE 882140
```

## Results

With 5,000 cars added in random order and 50,000 searches, the relaxed tree made 84% fewer rotations
(548 instead of 3,417). Its searches visited 11% more cars, and the whole run took 26% longer. In these
benchmarks, rotating less did not pay off. The full numbers are in `docs/part_c_results.md`.

## About

A project by [Aviv Chen](https://avivchen.dev), from optional, ungraded homework in Data Structures 1 at the Technion.
This README was written with AI too.
