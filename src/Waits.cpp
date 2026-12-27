extern "C" {
// Every wait of the SDK that a thread could be cancelled from, so condition
// variables and sem_wait, asked the kernel ten thousand times a second whether
// it was over: 5 % of the processor for each thread that waits, measured on a
// PSP-3000. Nothing here cancels a thread, so this one sleeps until it is.
// Same arguments and same answers: a semaphore, and milliseconds or nullptr.
int pte_osSemaphorePend(int semaphore,unsigned int *milliseconds);
int __wrap_pte_osSemaphoreCancellablePend(int semaphore,unsigned int *milliseconds){
    return pte_osSemaphorePend(semaphore,milliseconds);
}
}
