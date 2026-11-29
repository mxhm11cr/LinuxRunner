#pragma once
#import <Foundation/Foundation.h>
// stikdebug://enable-jit for this process. On TXM devices the request carries
// the universal.js script itself (script-data, base64url, as StikDebug reads
// it): a script-name alone only works when StikDebug's own scripts folder has
// a file of that name, and without a script StikDebug attaches and detaches,
// so nothing answers LinuxRunner's region request. script-name stays as the
// label StikDebug shows. scriptData is LinuxRunner's bundled copy
// (StikJIT.framework/universal.js); nil falls back to the name only.
static inline NSURL *LRStikDebugRequest(NSString *bundleID, int processID, BOOL preparedRegion, NSData *scriptData) {
    if (!bundleID.length || processID <= 0) return nil;
    NSURLComponents *components=[NSURLComponents componentsWithString:@"stikdebug://enable-jit"];
    NSMutableArray *items=[NSMutableArray arrayWithArray:@[
        [NSURLQueryItem queryItemWithName:@"bundle-id" value:bundleID],
        [NSURLQueryItem queryItemWithName:@"pid" value:[NSString stringWithFormat:@"%d",processID]]]];
    if(preparedRegion){
        [items addObject:[NSURLQueryItem queryItemWithName:@"script-name" value:@"universal.js"]];
        if(scriptData.length){
            NSString *b64=[scriptData base64EncodedStringWithOptions:0];
            b64=[[[b64 stringByReplacingOccurrencesOfString:@"+" withString:@"-"] stringByReplacingOccurrencesOfString:@"/" withString:@"_"] stringByReplacingOccurrencesOfString:@"=" withString:@""];
            [items addObject:[NSURLQueryItem queryItemWithName:@"script-data" value:b64]];
        }
    }
    components.queryItems=items;
    return components.URL;
}
