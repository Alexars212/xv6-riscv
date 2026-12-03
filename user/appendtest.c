// appendtest: tests for large O_APPEND writes (PA5 extra credit).
//
// Every record is LARGE bytes of one uppercase letter, or SMALL bytes of one
// lowercase letter. A record that another writer landed inside shows up as a
// letter that changes in the middle of a record, and a lost record shows up
// in the record counts and in the file size.
//
// usage: appendtest            run all tests
//        appendtest <name>     run tests whose name starts with <name>

#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/fcntl.h"
#include "user/user.h"

#define LARGE 8192 // three filewrite chunks (max is 3072 bytes)
#define SMALL 16
#define NPAIR 12   // large records per process in append_large_pair
#define NLARGE 10  // large records in append_large_small
#define NSMALL 400 // small records in append_large_small

static int failures;
static char *curtest;
static int badpos;
static char data[2 * NPAIR * LARGE + 16]; // whole file, read back to check

#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      printf("  FAIL %s: line %d: %s\n", curtest, __LINE__, #cond);    \
      failures++;                                                      \
      return;                                                          \
    }                                                                  \
  } while (0)

static int
hasprefix(char *s, char *prefix)
{
  while (*prefix)
    if (*s++ != *prefix++)
      return 0;
  return 1;
}

static int
newfile(char *path, char *init)
{
  int fd = open(path, O_CREATE | O_TRUNC | O_WRONLY);
  if (fd < 0)
    return -1;
  int n = strlen(init);
  if (write(fd, init, n) != n) {
    close(fd);
    return -1;
  }
  close(fd);
  return 0;
}

static int
readall(char *path, char *buf, int max)
{
  int fd = open(path, O_RDONLY);
  if (fd < 0)
    return -1;
  int n = 0, r;
  while (n < max && (r = read(fd, buf + n, max - n)) > 0)
    n += r;
  close(fd);
  return n;
}

// Check that buf[start..len) is a sequence of whole records. Returns 0 if so
// and sets count[0..25] to the number of records of each letter. Returns -1
// if some record is torn or cut short, and sets badpos to where it starts.
static int
parse(char *buf, int len, int start, int *count)
{
  int p = start;
  for (int i = 0; i < 26; i++)
    count[i] = 0;
  while (p < len) {
    char c = buf[p];
    int size;
    badpos = p;
    if (c >= 'A' && c <= 'Z')
      size = LARGE;
    else if (c >= 'a' && c <= 'z')
      size = SMALL;
    else
      return -1;
    if (p + size > len)
      return -1;
    for (int j = 1; j < size; j++)
      if (buf[p + j] != c)
        return -1;
    count[(c | 0x20) - 'a']++;
    p += size;
  }
  return 0;
}

// Child process: open apt_f with O_APPEND and append count records of
// size bytes, each one in a single write() call.
static int
appender(char letter, int size, int count)
{
  static char rec[LARGE];
  int f = open("apt_f", O_WRONLY | O_APPEND);
  if (f < 0)
    return 1;
  memset(rec, letter, size);
  for (int i = 0; i < count; i++)
    if (write(f, rec, size) != size)
      return 1;
  close(f);
  return 0;
}

// Child process: an ordinary writer (no O_APPEND) that overwrites the first
// byte of apt_f, over and over, with a separate open each time.
static int
ordinary(int times)
{
  for (int i = 0; i < times; i++) {
    int f = open("apt_f", O_WRONLY);
    if (f < 0)
      return 1;
    if (write(f, "z", 1) != 1)
      return 1;
    close(f);
  }
  return 0;
}

// Two processes each append large records of their own letter.
static void
append_large_pair(void)
{
  struct stat st;
  int count[26], s1, s2, len, rc;

  CHECK(newfile("apt_f", "") == 0);
  for (int c = 0; c < 2; c++)
    if (fork() == 0)
      exit(appender('A' + c, LARGE, NPAIR));
  wait(&s1);
  wait(&s2);
  CHECK(s1 == 0 && s2 == 0);
  CHECK(stat("apt_f", &st) == 0 && st.size == 2 * NPAIR * LARGE);
  len = readall("apt_f", data, sizeof(data));
  CHECK(len == 2 * NPAIR * LARGE);
  rc = parse(data, len, 0, count);
  if (rc < 0)
    printf("  torn or cut-short record near offset %d\n", badpos);
  CHECK(rc == 0);
  CHECK(count[0] == NPAIR && count[1] == NPAIR);
  unlink("apt_f");
}

// One process appends large records while another appends small ones.
static void
append_large_small(void)
{
  struct stat st;
  int count[26], s1, s2, len, rc;

  CHECK(newfile("apt_f", "") == 0);
  if (fork() == 0)
    exit(appender('A', LARGE, NLARGE));
  if (fork() == 0)
    exit(appender('b', SMALL, NSMALL));
  wait(&s1);
  wait(&s2);
  CHECK(s1 == 0 && s2 == 0);
  CHECK(stat("apt_f", &st) == 0 && st.size == NLARGE * LARGE + NSMALL * SMALL);
  len = readall("apt_f", data, sizeof(data));
  CHECK(len == NLARGE * LARGE + NSMALL * SMALL);
  rc = parse(data, len, 0, count);
  if (rc < 0)
    printf("  torn or cut-short record near offset %d\n", badpos);
  CHECK(rc == 0);
  CHECK(count[0] == NLARGE && count[1] == NSMALL);
  unlink("apt_f");
}

// Two appenders of large records plus three ordinary writers on the same
// file at the same time. Must finish (a hang here means a deadlock). The file
// starts with one pad byte that the ordinary writers keep overwriting, so
// the records start at offset 1.
static void
append_vs_ordinary(void)
{
  struct stat st;
  int count[26], status, bad = 0, len, rc;

  CHECK(newfile("apt_f", "p") == 0);
  if (fork() == 0)
    exit(appender('A', LARGE, 6));
  if (fork() == 0)
    exit(appender('B', LARGE, 4));
  for (int c = 0; c < 3; c++)
    if (fork() == 0)
      exit(ordinary(100));
  for (int c = 0; c < 5; c++) {
    wait(&status);
    if (status != 0)
      bad = 1;
  }
  CHECK(!bad);
  CHECK(stat("apt_f", &st) == 0 && st.size == 1 + 10 * LARGE);
  len = readall("apt_f", data, sizeof(data));
  CHECK(len == 1 + 10 * LARGE);
  rc = parse(data, len, 1, count);
  if (rc < 0)
    printf("  torn or cut-short record near offset %d\n", badpos);
  CHECK(rc == 0);
  CHECK(count[0] == 6 && count[1] == 4);
  unlink("apt_f");
}

struct test {
  void (*f)(void);
  char *name;
} tests[] = {
  {append_large_pair, "append_large_pair"},
  {append_large_small, "append_large_small"},
  {append_vs_ordinary, "append_vs_ordinary"},
  {0, 0},
};

int
main(int argc, char *argv[])
{
  char *prefix = argc > 1 ? argv[1] : "";
  int ran = 0;
  for (struct test *t = tests; t->name; t++) {
    if (!hasprefix(t->name, prefix))
      continue;
    int before = failures;
    curtest = t->name;
    printf("test %s: ", t->name);
    t->f();
    if (failures == before)
      printf("OK\n");
    ran++;
  }
  if (ran == 0)
    printf("appendtest: no test matches %s\n", prefix);
  else if (failures == 0)
    printf("appendtest: ALL %d TESTS PASSED\n", ran);
  else
    printf("appendtest: %d FAILURE(S)\n", failures);
  exit(failures != 0);
}
