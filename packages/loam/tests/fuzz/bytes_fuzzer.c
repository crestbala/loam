/* bytes_fuzzer.c: libFuzzer over `bytes.loam`, appended to its emitted C (built
   with -Dmain=loam_program). FUZZ_TARGET is the index of a target. Each input
   is an exact heap copy, so a read past it is a report. */
int LLVMFuzzerInitialize(int *argc, char ***argv) {
    char *none[] = {"bytes", NULL};
    (void)argc;
    (void)argv;
    loam_program(1, none);
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    char *copy = (char *)malloc(size ? size : 1);
    if (size) memcpy(copy, data, size);
    loam_one(FUZZ_TARGET, &(loam_str){copy, (int32_t)size, 0});
    free(copy);
    return 0;
}
