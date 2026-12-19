/* iOS ROM import: the first-launch screen.
 *
 * The desktop host resolves a ROM from argv / beside-exe / rom.cfg / a
 * shell file picker. None of that exists in an iOS app, and the old stub
 * picker simply reported "none", so the host exited before any window
 * existed and the player saw a black screen.
 *
 * This replaces the stub with the real iOS flow:
 *   1. A ROM already in the app's Documents directory (dropped there via
 *      the Files app, which UIFileSharingEnabled exposes) is used as-is.
 *   2. Otherwise an on-screen message says clearly that no ROM is
 *      imported yet, with an Import button opening the document picker.
 *      The picked file is copied into Documents/KillerInstinct.sfc so
 *      later launches boot straight into the game.
 *   3. Cancelling returns to that message, never to a black screen.
 * Identity verification stays with the host: if the imported file is not
 * the USA v1.1 dump, the host calls back here and the message says so.
 */
#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include <stddef.h>
#include <string.h>

static NSString *g_last_returned = nil;
static UIWindow *g_import_window = nil;
static UILabel *g_import_label = nil;

static NSString *ki_documents_dir(void) {
    NSArray<NSString *> *dirs = NSSearchPathForDirectoriesInDomains(
        NSDocumentDirectory, NSUserDomainMask, YES);
    return dirs.count ? dirs[0] : NSTemporaryDirectory();
}

static NSString *ki_rom_in_documents(void) {
    NSString *docs = ki_documents_dir();
    NSFileManager *fm = [NSFileManager defaultManager];
    NSString *preferred = [docs stringByAppendingPathComponent:@"KillerInstinct.sfc"];
    if ([fm fileExistsAtPath:preferred]) return preferred;
    NSArray<NSString *> *files =
        [[fm contentsOfDirectoryAtPath:docs error:nil]
            sortedArrayUsingSelector:@selector(localizedCaseInsensitiveCompare:)];
    for (NSString *name in files) {
        NSString *ext = name.pathExtension.lowercaseString;
        if ([ext isEqualToString:@"sfc"] || [ext isEqualToString:@"smc"])
            return [docs stringByAppendingPathComponent:name];
    }
    return nil;
}

static UIViewController *ki_presenter(void) {
    for (UIScene *scene in UIApplication.sharedApplication.connectedScenes) {
        if (![scene isKindOfClass:[UIWindowScene class]]) continue;
        for (UIWindow *window in ((UIWindowScene *)scene).windows) {
            if (window.rootViewController) return window.rootViewController;
        }
    }
    if (!g_import_window) {
        CGRect bounds = UIScreen.mainScreen.bounds;
        g_import_window = [[UIWindow alloc] initWithFrame:bounds];
        UIViewController *vc = [[UIViewController alloc] init];
        vc.view.backgroundColor =
            [UIColor colorWithRed:0.04 green:0.10 blue:0.05 alpha:1.0];
        g_import_label = [[UILabel alloc] initWithFrame:CGRectInset(bounds, 32, 32)];
        g_import_label.autoresizingMask =
            UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
        g_import_label.numberOfLines = 0;
        g_import_label.textAlignment = NSTextAlignmentCenter;
        g_import_label.textColor = UIColor.whiteColor;
        g_import_label.font = [UIFont boldSystemFontOfSize:24];
        [vc.view addSubview:g_import_label];
        g_import_window.rootViewController = vc;
    }
    [g_import_window makeKeyAndVisible];
    return g_import_window.rootViewController;
}

@interface KiRomPickerDelegate : NSObject <UIDocumentPickerDelegate>
@property (nonatomic, strong) NSString *pickedPath;
@property (nonatomic, assign) BOOL finished;
@end

@implementation KiRomPickerDelegate
- (void)documentPicker:(UIDocumentPickerViewController *)controller
    didPickDocumentsAtURLs:(NSArray<NSURL *> *)urls {
    (void)controller;
    NSURL *url = urls.firstObject;
    if (url) {
        BOOL scoped = [url startAccessingSecurityScopedResource];
        NSString *dest = [ki_documents_dir()
            stringByAppendingPathComponent:@"KillerInstinct.sfc"];
        NSFileManager *fm = [NSFileManager defaultManager];
        [fm removeItemAtPath:dest error:nil];
        NSError *error = nil;
        if ([fm copyItemAtPath:url.path toPath:dest error:&error]) {
            self.pickedPath = dest;
        } else {
            NSLog(@"Killer Instinct ROM import copy failed: %@", error);
        }
        if (scoped) [url stopAccessingSecurityScopedResource];
    }
    self.finished = YES;
}
- (void)documentPickerWasCancelled:(UIDocumentPickerViewController *)controller {
    (void)controller;
    self.finished = YES;
}
@end

/* Show the message + Import alert, then the document picker if chosen.
 * Blocks the caller (pumping the run loop on the main thread) until the
 * player imports a file or cancels. Returns the imported path or nil. */
static NSString *ki_show_import_screen(NSString *message) {
    __block NSString *result = nil;
    __block BOOL done = NO;
    KiRomPickerDelegate *delegate = [[KiRomPickerDelegate alloc] init];

    dispatch_async(dispatch_get_main_queue(), ^{
        UIViewController *presenter = ki_presenter();
        if (g_import_label) {
            g_import_label.text = [NSString stringWithFormat:
                @"Killer Instinct\n\n%@", message];
        }
        UIAlertController *alert = [UIAlertController
            alertControllerWithTitle:@"No ROM imported"
            message:message
            preferredStyle:UIAlertControllerStyleAlert];
        [alert addAction:[UIAlertAction
            actionWithTitle:@"Import ROM"
            style:UIAlertActionStyleDefault
            handler:^(UIAlertAction *action) {
                (void)action;
                UIDocumentPickerViewController *picker =
                    [[UIDocumentPickerViewController alloc]
                        initForOpeningContentTypes:@[UTTypeData]
                        asCopy:YES];
                picker.delegate = delegate;
                picker.allowsMultipleSelection = NO;
                [presenter presentViewController:picker
                                        animated:YES
                                      completion:nil];
                /* Poll for the delegate from the main run loop. */
                dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
                    while (!delegate.finished)
                        [NSThread sleepForTimeInterval:0.05];
                    dispatch_async(dispatch_get_main_queue(), ^{
                        result = delegate.pickedPath;
                        done = YES;
                    });
                });
            }]];
        [alert addAction:[UIAlertAction
            actionWithTitle:@"Use the Files app"
            style:UIAlertActionStyleDefault
            handler:^(UIAlertAction *action) {
                (void)action;
                UIAlertController *help = [UIAlertController
                    alertControllerWithTitle:@"Files app"
                    message:@"Copy your Killer Instinct USA v1.1 ROM "
                             "(.sfc or .smc) into Files > On My iPhone > "
                             "Killer Instinct, then relaunch the app. "
                             "Or tap Import ROM here."
                    preferredStyle:UIAlertControllerStyleAlert];
                [help addAction:[UIAlertAction
                    actionWithTitle:@"OK"
                    style:UIAlertActionStyleDefault
                    handler:^(UIAlertAction *ok) {
                        (void)ok;
                        done = YES; /* caller loops back to this screen */
                    }]];
                [presenter presentViewController:help
                                        animated:YES
                                      completion:nil];
            }]];
        [presenter presentViewController:alert animated:YES completion:nil];
    });

    if ([NSThread isMainThread]) {
        while (!done) {
            [[NSRunLoop currentRunLoop]
                runMode:NSDefaultRunLoopMode
                beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
        }
    } else {
        while (!done) [NSThread sleepForTimeInterval:0.05];
    }
    return result;
}

int snesrecomp_pick_rom_file(char *out, size_t max_len) {
    if (!out || max_len == 0) return 0;
    out[0] = '\0';
    @autoreleasepool {
        for (;;) {
            NSString *candidate = ki_rom_in_documents();
            if (candidate && ![candidate isEqualToString:g_last_returned]) {
                g_last_returned = candidate;
                strncpy(out, candidate.UTF8String, max_len - 1);
                out[max_len - 1] = '\0';
                return 1;
            }
            /* Either nothing imported yet, or the host rejected the file
             * we just handed it (wrong revision). Say which, on screen. */
            NSString *message = candidate
                ? @"That ROM is not Killer Instinct USA v1.1 "
                   "(CRC32 09e9a04e). Import the correct ROM to play."
                : @"Killer Instinct needs your own Killer Instinct "
                   "USA v1.1 ROM (.sfc or .smc). No ROM is imported yet. "
                   "Tap Import ROM and pick your file.";
            NSString *imported = ki_show_import_screen(message);
            if (imported) {
                g_last_returned = imported;
                strncpy(out, imported.UTF8String, max_len - 1);
                out[max_len - 1] = '\0';
                return 1;
            }
            /* Cancelled: loop back to the message screen, not black. */
        }
    }
}
