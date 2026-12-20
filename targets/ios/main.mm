// SPDX-License-Identifier: GPL-3.0-only
// Trial shell: Studio in a WKWebView over the native engine.
// Environment (simulator and USB launches only): WS_NULL_AUDIO=1, WS_BENCH=1, WS_EVAL=<js to run after load>,
// WS_TRIAL=1 (a virtual MIDI keyboard that plays, and a status line every 5 s).
#include "engine_host.h"
#include <chrono>
#include <iostream>
#include <mach/mach_time.h>
#import <CoreMIDI/CoreMIDI.h>
#import <UIKit/UIKit.h>
#import <WebKit/WebKit.h>
static NSString *const kBridge = @R"JS(
(() => {
  const listeners = new Set(); let hello = null, asked = false;
  const post = (kind, body) => webkit.messageHandlers.engine.postMessage({ kind, body });
  window.__wsPush = m => {
    if (m.type === 'hello') hello = m;
    for (const l of [...listeners]) { try { l(m); } catch (e) { console.error(e); } }
  };
  for (const level of ['error', 'warn']) {
    const old = console[level];
    console[level] = (...a) => { post('log', level + ': ' + a.map(String).join(' ')); old(...a); };
  }
  addEventListener('error', e => post('log', 'uncaught: ' + e.message + ' ' + e.filename + ':' + e.lineno));
  addEventListener('unhandledrejection', e => post('log', 'rejection: ' + e.reason));
  window.wirescape = Object.freeze({
    send: m => post('send', JSON.stringify(m)),
    onMessage(l) {
      listeners.add(l);
      if (hello) queueMicrotask(() => listeners.has(l) && l(hello));
      if (!asked) { asked = true; post('ready', ''); }
      return () => listeners.delete(l);
    },
    openPatch: () => Promise.resolve(null),
    savePatch: () => Promise.resolve(null),
    platform: 'darwin',
  });
})();
)JS";
@interface StudioFiles : NSObject <WKURLSchemeHandler>
@end
@implementation StudioFiles
- (void)webView:(WKWebView *)view startURLSchemeTask:(id<WKURLSchemeTask>)task {
    NSURL *url = task.request.URL;
    NSString *path = url.path.length > 1 ? url.path : @"/index.html";
    NSString *root = [NSBundle.mainBundle.resourcePath stringByAppendingPathComponent:@"studio"];
    NSString *file = [root stringByAppendingPathComponent:path].stringByStandardizingPath;
    const bool inside = [file hasPrefix:[root.stringByStandardizingPath stringByAppendingString:@"/"]];
    NSData *data = inside ? [NSData dataWithContentsOfFile:file] : nil;
    NSDictionary *types = @{@"html" : @"text/html", @"js" : @"text/javascript", @"css" : @"text/css",
                            @"json" : @"application/json", @"svg" : @"image/svg+xml", @"woff2" : @"font/woff2",
                            @"woff" : @"font/woff", @"png" : @"image/png"};
    NSString *type = types[file.pathExtension] ?: @"application/octet-stream";
    if (!data) std::cerr << "studio-file missing " << path.UTF8String << std::endl;
    [task didReceiveResponse:[[NSHTTPURLResponse alloc] initWithURL:url
                                                         statusCode:data ? 200 : 404
                                                        HTTPVersion:@"HTTP/1.1"
                                                       headerFields:@{@"Content-Type" : type}]];
    [task didReceiveData:data ?: NSData.data];
    [task didFinish];
}
- (void)webView:(WKWebView *)view stopURLSchemeTask:(id<WKURLSchemeTask>)task {
}
@end
@interface StudioController : UIViewController <WKScriptMessageHandler, WKNavigationDelegate>
@end
@implementation StudioController {
    WKWebView *_web;
    std::string _status, _telemetry;
    MIDIEndpointRef _keys;
    int _beat;
    std::unique_ptr<wirescape::ios::EngineHost> _engine;
    uint64_t _messages, _bytes;
}
- (void)viewDidLoad {
    [super viewDidLoad];
    WKWebViewConfiguration *configuration = [WKWebViewConfiguration new];
    [configuration setURLSchemeHandler:[StudioFiles new] forURLScheme:@"wirescape"];
    [configuration.userContentController
        addUserScript:[[WKUserScript alloc] initWithSource:kBridge
                                             injectionTime:WKUserScriptInjectionTimeAtDocumentStart
                                          forMainFrameOnly:YES]];
    [configuration.userContentController addScriptMessageHandler:self name:@"engine"];
    _web = [[WKWebView alloc] initWithFrame:self.view.bounds configuration:configuration];
    _web.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    _web.scrollView.scrollEnabled = NO;
    _web.scrollView.contentInsetAdjustmentBehavior = UIScrollViewContentInsetAdjustmentNever;
    _web.navigationDelegate = self;
    if (@available(iOS 16.4, *)) _web.inspectable = YES;
    [self.view addSubview:_web];
    [_web loadRequest:[NSURLRequest requestWithURL:[NSURL URLWithString:@"wirescape://studio/index.html"]]];
}
- (void)startEngine {
    NSString *support = NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES)[0];
    std::vector<std::string> arguments{NSBundle.mainBundle.executablePath.UTF8String, "--settings",
                                       [support stringByAppendingPathComponent:@"settings.json"].UTF8String,
                                       "--block", "128"};
    if (getenv("WS_NULL_AUDIO")) arguments.push_back("--null-audio");
    else arguments.insert(arguments.end(), {"--confirm-audio", "--confirm-midi"});
    __weak StudioController *weak = self;
    _engine = std::make_unique<wirescape::ios::EngineHost>(arguments, [weak](std::string json) {
        NSString *text = [[NSString alloc] initWithBytes:json.data() length:json.size() encoding:NSUTF8StringEncoding];
        NSString *call = [NSString stringWithFormat:@"__wsPush(%@)", text];
        const size_t size = json.size();
        const bool first = json.find("\"type\":\"hello\"") != std::string::npos;
        dispatch_async(dispatch_get_main_queue(), ^{
            StudioController *me = weak;
            if (!me) return;
            me->_messages++;
            me->_bytes += size;
            if (json.find("\"type\":\"status\"") != std::string::npos) me->_status = json;
            if (json.find("\"type\":\"telemetry\"") != std::string::npos) me->_telemetry = json;
            if (first) std::cerr << "engine hello bytes=" << size << std::endl;
            [me->_web evaluateJavaScript:call completionHandler:nil];
        });
    });
}
// Trial only: another "app's" keyboard, stamped with the host clock like a real one.
- (void)startTrial {
    MIDIClientRef client = 0;
    const OSStatus made = MIDIClientCreate(CFSTR("Trial"), nullptr, nullptr, &client);
    const OSStatus source = MIDISourceCreate(client, CFSTR("Trial Keys"), &_keys);
    const auto steady = std::chrono::steady_clock::now().time_since_epoch();
    mach_timebase_info_data_t base;
    mach_timebase_info(&base);
    std::cerr << "trial midi client=" << made << " source=" << source << " steady_minus_mach_ms="
              << double(std::chrono::duration_cast<std::chrono::nanoseconds>(steady).count()) / 1e6 -
                     double(mach_absolute_time()) * base.numer / base.denom / 1e6
              << std::endl;
    [NSTimer scheduledTimerWithTimeInterval:0.25 repeats:YES block:^(NSTimer *) {
        static const Byte notes[] = {48, 60, 55, 67};
        const Byte note = notes[(self->_beat / 2) % 4];
        const Byte bytes[3] = {Byte(self->_beat % 2 ? 0x80 : 0x90), note, 100};
        self->_beat++;
        MIDIPacketList list;
        MIDIPacket *packet = MIDIPacketListInit(&list);
        MIDIPacketListAdd(&list, sizeof(list), packet, mach_absolute_time(), 3, bytes);
        MIDIReceived(self->_keys, &list);
    }];
    [NSTimer scheduledTimerWithTimeInterval:5 repeats:YES block:^(NSTimer *) {
        std::cerr << "status " << self->_status.substr(0, 900) << std::endl
                  << "telemetry " << self->_telemetry.substr(0, 500) << std::endl;
    }];
}
- (void)userContentController:(WKUserContentController *)c didReceiveScriptMessage:(WKScriptMessage *)message {
    NSString *kind = message.body[@"kind"], *body = message.body[@"body"];
    if ([kind isEqual:@"ready"]) {
        if (!_engine) {
            [self startEngine];
            if (getenv("WS_TRIAL")) [self startTrial];
        }
    } else if ([kind isEqual:@"send"] && _engine) _engine->send(body.UTF8String);
    else if ([kind isEqual:@"log"]) std::cerr << "studio " << body.UTF8String << std::endl;
}
- (void)webView:(WKWebView *)view didFinishNavigation:(WKNavigation *)navigation {
    std::cerr << "studio loaded" << std::endl;
    const char *script = getenv("WS_EVAL");
    if (!script) return;
    NSString *source = @(script);
    for (int at : {8, 20, 35})
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, at * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
            std::cerr << "bridge messages=" << self->_messages << " bytes=" << self->_bytes << std::endl;
            [view callAsyncJavaScript:source
                            arguments:nil
                              inFrame:nil
                       inContentWorld:WKContentWorld.pageWorld
                    completionHandler:^(id value, NSError *error) {
                        NSString *line = [NSString stringWithFormat:@"%@ %@", value, error ?: @""];
                        std::cerr << "eval " << line.UTF8String << std::endl;
                    }];
        });
}
@end
@interface SceneDelegate : UIResponder <UIWindowSceneDelegate>
@property(nonatomic, strong) UIWindow *window;
@end
@implementation SceneDelegate
- (void)scene:(UIScene *)scene willConnectToSession:(UISceneSession *)s options:(UISceneConnectionOptions *)o {
    self.window = [[UIWindow alloc] initWithWindowScene:(UIWindowScene *)scene];
    self.window.rootViewController = [StudioController new];
    [self.window makeKeyAndVisible];
}
@end
@interface AppDelegate : UIResponder <UIApplicationDelegate>
@end
@implementation AppDelegate
@end
int main(int argc, char **argv) {
    if (getenv("WS_BENCH")) {
        @autoreleasepool {
            std::vector<std::string> patches;
            for (NSString *path in [[NSBundle.mainBundle pathsForResourcesOfType:@"json" inDirectory:@"bench"]
                     sortedArrayUsingSelector:@selector(compare:)])
                patches.push_back(path.UTF8String);
            return wirescape::ios::bench(patches, 10, 128);
        }
    }
    @autoreleasepool {
        return UIApplicationMain(argc, argv, nil, NSStringFromClass(AppDelegate.class));
    }
}
