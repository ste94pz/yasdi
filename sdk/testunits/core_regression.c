/* Regression tests for pool alignment/clearing and bounded path operations. */
#include "os.h"
#include "lists.h"
#include "mempool.h"
#include "tools.h"
#include "byteorder.h"
#include "minqueue.h"
#include "scheduler.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr); return 1; } } while (0)

static int calls;
static void count_task(void *unused) { (void)unused; ++calls; }

int main(void)
{
   TMemPool pool;
   unsigned char *a, *b, *c;
   char path[16] = "/tmp";
   char extracted[8] = "old";
   int i;
   BYTE wire[8];
   DWORD value = 0xfedcba98u;
   TMemPool_Init(&pool, 3, 5, 37, FALSE);
   a = TMemPool_AllocElem(&pool, MP_CLEAR);
   b = TMemPool_AllocElem(&pool, MP_CLEAR);
   c = TMemPool_AllocElem(&pool, MP_CLEAR);
   CHECK(a && b && c);
   CHECK((uintptr_t)a % _Alignof(max_align_t) == 0);
   CHECK((uintptr_t)b % _Alignof(max_align_t) == 0);
   CHECK((uintptr_t)c % _Alignof(max_align_t) == 0);
   memset(a, 0xab, 37);
   TMemPool_FreeElem(&pool, a);
   a = TMemPool_AllocElem(&pool, MP_CLEAR);
   CHECK(a);
   for (i = 0; i < 37; i++) CHECK(a[i] == 0);
   TMemPool_FreeElem(&pool, a);
   TMemPool_FreeElem(&pool, b);
   TMemPool_FreeElem(&pool, c);
   TMemPool_Free(&pool);
   CHECK(Tools_PathAddSized(path, sizeof(path), "yasdi"));
   CHECK(strcmp(path, "/tmp/yasdi") == 0);
   CHECK(!Tools_PathAddSized(path, sizeof(path), "too-long-to-fit"));
   CHECK(strcmp(path, "/tmp/yasdi") == 0);
   CHECK(Tools_PathExtractPath(extracted, "/yasdi.ini", sizeof(extracted)-1) == 1);
   CHECK(strcmp(extracted, "/") == 0);
   CHECK(Tools_PathExtractFile(extracted, "/tmp/very-long-name", sizeof(extracted)-1) == 7);
   CHECK(strcmp(extracted, "very-lo") == 0);
   hostToBe32(value, wire);
   CHECK(wire[0] == 0xfe && wire[3] == 0x98 && be32ToHost(wire) == value);
   hostToLe32(value, wire);
   CHECK(le32ToHost(wire) == value);
   hostToLe32f(-1.25f, wire);
   CHECK(le32fToHost(wire) == -1.25f);
   WriteDWORD(wire+1, value);
   CHECK(GetDWORD(wire+1) == value);
   {
      TMinQueue queue;
      TMinNode node = {0};
      TTask task;
      memset(&queue, 0xa5, sizeof(queue));
      TMinQueue_Init(&queue);
      CHECK(queue.waitingTask == NULL && queue.waitingTimer == NULL);
      TSchedule_InitPaused();
      TTask_Init2(&task, count_task, TF_INTERVAL_ETERNITY);
      TSchedule_AddTask(&task);
      TMinQueue_AddListenerTask(&queue, &task);
      TSchedule_MainExecute();
      CHECK(calls == 0);
      TMinQueue_AddMsg(&queue, &node);
      TSchedule_MainExecute();
      CHECK(calls == 1);
      TSchedule_MainExecute();
      CHECK(calls == 1);
      CHECK(TMinQueue_GetMsg(&queue) == &node);
      CHECK(TMinQueue_GetMsg(&queue) == NULL);
      os_thread_MutexDestroy(&queue.messageQueue.Mutex);
      TSchedule_Destructor();
   }
   puts("PASS: aligned pool, zeroed reuse, bounded paths, task signals and queue");
   return 0;
}
