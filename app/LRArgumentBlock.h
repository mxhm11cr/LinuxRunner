// Builds the NUL-separated argument block do_execve() takes, sized to the
// command: every string and its NUL, then a final NUL. There is no fixed
// buffer, so a long "sh -c <script>" boot command (NixOS's is ~4.4 KB) is
// passed whole instead of being cut at 4 KB. Header-only so the host test
// (tests/host/argument_block_test.m) exercises the same code as the app.
#ifndef LR_ARGUMENT_BLOCK_H
#define LR_ARGUMENT_BLOCK_H
#import <Foundation/Foundation.h>
#include <string.h>

static inline NSData *LRArgumentBlock(NSArray<NSString *> *command) {
    NSMutableData *block = [NSMutableData data];
    for (NSString *argument in command) {
        const char *c = argument.UTF8String ?: "";
        [block appendBytes:c length:strlen(c) + 1];
    }
    [block appendBytes:"" length:1];
    return block;
}
#endif
