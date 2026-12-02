# TechnicianScheduler

A console simulation, written in C, of four technicians being assigned to repair tasks. Tasks arrive over time and the program decides which technician handles which task, using different scheduling algorithms.

## Features

- Reads tasks from a text file, with validation (a bad line is reported with its line number and skipped)
- Four technicians (T1 to T4) and three locations: `LAB_A`, `LAB_B`, `DERSLIK_3`
- Scheduling algorithms: Shortest Job, Priority, Round Robin, and a custom location-aware algorithm
- Step the clock forward by 1 unit, by N units, or jump to a specific time
- Task and technician status views, statistics (completed tasks, makespan, average waiting time)
- Side-by-side comparison of the algorithms

## Task file format

One task per line, six fields. Lines starting with `#` are comments.

```
ID  ARRIVAL_TIME  DURATION  PRIORITY(1-5)  TASK_TYPE  LOCATION
1 0 4 2 SISTEM_KURULUMU LAB_A
```

A sample file, `gorevler.txt`, is included.

## Build and run

Requires `gcc` (or any C compiler):

```bash
gcc -Wall -Wextra -o technician main.c
./technician
```

The program asks for the path of the task file first. Type `gorevler.txt` to use the sample.

## Example session

```
gorevler.txt dosyasinin yolunu giriniz (cikis icin q)--> gorevler.txt
Toplam okunan gecerli gorev sayisi: 10 (reddedilen satir: 0)
```

Choose `1` to pick an algorithm, `8` to jump to a time, and `9` to see the statistics. The menu text is in Turkish.
