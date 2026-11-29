// Regression: the app's boot/terminal argv block was a fixed 4096-byte buffer
// that silently cut long commands. NixOS's boot command (~4.4 KB) lost its
// tail, bash exited 2 on a syntax error, and the guest init exit took the app
// down. Build: clang -fobjc-arc -framework Foundation -Iapp \
//   tests/host/argument_block_test.m -o /tmp/argument_block_test
#import "LRArgumentBlock.h"
#include <stdio.h>
#include <stdlib.h>

static int failures;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

int main(void) {
    @autoreleasepool {
        NSData *empty = LRArgumentBlock(@[]);
        CHECK(empty.length == 1 && ((const char *)empty.bytes)[0] == '\0');

        NSData *small = LRArgumentBlock(@[@"/bin/sh", @"-c", @"echo ok"]);
        CHECK(small.length == sizeof("/bin/sh") + sizeof("-c") + sizeof("echo ok") + 1);
        CHECK(memcmp(small.bytes, "/bin/sh\0-c\0echo ok\0\0", small.length) == 0);

        // A script well past the old 4096-byte buffer survives byte for byte,
        // including its last line.
        NSMutableString *script = [NSMutableString string];
        while (script.length < 20000) [script appendString:@"echo line; "];
        [script appendString:@"echo LAST_LINE"];
        NSString *bash = @"/nix/store/0000000000000000000000000000000-bash-5.3/bin/bash";
        NSData *large = LRArgumentBlock(@[bash, @"-c", script]);
        const char *b = large.bytes;
        CHECK(large.length == bash.length + 1 + 3 + script.length + 1 + 1);
        CHECK(strcmp(b, bash.UTF8String) == 0);
        CHECK(strcmp(b + bash.length + 1, "-c") == 0);
        CHECK(strcmp(b + bash.length + 4, script.UTF8String) == 0);
        CHECK(b[large.length - 2] == '\0' && b[large.length - 1] == '\0');

        // Multi-byte UTF-8 is counted in bytes, not characters.
        NSData *utf8 = LRArgumentBlock(@[@"čćž"]);
        CHECK(utf8.length == strlen("čćž") + 2);
    }
    if (failures) return 1;
    puts("argument_block_test: PASS");
    return 0;
}
