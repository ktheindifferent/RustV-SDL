/* Run the upstream MinGW report reconstruction fixtures in one process.
   SPDX-License-Identifier: Zlib */
#define SDL_MAIN_HANDLED
#define SDL_MAIN_NOIMPL
#define hid_winapi_descriptor_reconstruct_pp_data SDL_hid_winapi_descriptor_reconstruct_pp_data
#define main check_one_descriptor
#include "hidapi/windows/test/hid_report_reconstructor_test.c"
#undef main

int main(int argc, char **argv)
{
    if (argc < 3 || (argc - 1) % 2) {
        return EXIT_FAILURE;
    }
    for (int i = 1; i < argc; i += 2) {
        char *input[] = { argv[0], argv[i], argv[i + 1], NULL };
        if (check_one_descriptor(3, input) != EXIT_SUCCESS) {
            return EXIT_FAILURE;
        }
    }
    return EXIT_SUCCESS;
}
