/* libFuzzer harness for the IPC JSON body parser. Clang only; built with
 * -DMW_BUILD_FUZZER=ON (see scripts/fuzz.sh). */
#include <mw/json.h>
#include <stddef.h>
#include <stdint.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    mw_json_obj obj;

    (void)mw_json_parse((const char *)data, size, &obj);
    return 0;
}
