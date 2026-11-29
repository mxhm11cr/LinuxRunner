#import <Foundation/Foundation.h>
#include <assert.h>
#import "app/LinuxRunner/StikDebugRequest.h"
// Decodes script-data the way StikDebug does (base64url -> base64, padding).
static NSData *stikDecode(NSString *value) {
    NSString *b=[[value stringByReplacingOccurrencesOfString:@"-" withString:@"+"] stringByReplacingOccurrencesOfString:@"_" withString:@"/"];
    NSUInteger pad=4-(b.length%4); if(pad<4)b=[b stringByPaddingToLength:b.length+pad withString:@"=" startingAtIndex:0];
    return [[NSData alloc] initWithBase64EncodedString:b options:0];
}
int main(void) { @autoreleasepool {
    // Bytes whose base64 has '+', '/' and padding.
    unsigned char raw[]={0xfb,0xff,0xfe,'J','S',0x0a,0x3f};
    NSData *script=[NSData dataWithBytes:raw length:sizeof raw];
    for(int prepared=0;prepared<2;prepared++) for(int withScript=0;withScript<2;withScript++) {
        NSURL *url=LRStikDebugRequest(@"dev.linuxrunner.app",1234,prepared,withScript?script:nil);
        NSURLComponents *parts=[NSURLComponents componentsWithURL:url resolvingAgainstBaseURL:NO];
        assert([parts.scheme isEqual:@"stikdebug"] && [parts.host isEqual:@"enable-jit"]);
        NSMutableDictionary *items=[NSMutableDictionary dictionary];
        for(NSURLQueryItem *item in parts.queryItems)items[item.name]=item.value;
        assert([items[@"bundle-id"] isEqual:@"dev.linuxrunner.app"]);
        assert([items[@"pid"] isEqual:@"1234"]);
        assert(prepared ? [items[@"script-name"] isEqual:@"universal.js"] : items[@"script-name"]==nil);
        if(prepared&&withScript){
            NSString *value=[items[@"script-data"] stringByRemovingPercentEncoding];
            assert([value rangeOfCharacterFromSet:[NSCharacterSet characterSetWithCharactersInString:@"+/="]].location==NSNotFound);
            assert([stikDecode(value) isEqual:script]);
        } else assert(items[@"script-data"]==nil);
        assert(items.count==(prepared?(withScript?4:3):2));
    }
    assert(!LRStikDebugRequest(@"",1234,YES,script));
    assert(!LRStikDebugRequest(@"dev.linuxrunner.app",0,YES,script));
    puts("STIKDEBUG_REQUEST_PASS");
    return 0;
} }
