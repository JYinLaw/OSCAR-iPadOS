/* OSCAR for iPadOS: document picker, card copy and share sheet (UIKit part)
 *
 * Copyright (c) 2026 The OSCAR Team
 *
 * This file is subject to the terms and conditions of the GNU General Public
 * License. See the file COPYING in the main directory of the source code
 * for more details. */

// Compiled with -fobjc-arc (see oscar.pro).

#include "oscarmobile.h"

#include <QApplication>
#include <QDebug>
#include <QDir>
#include <QEventLoop>
#include <QMessageBox>
#include <QPointer>
#include <QProgressDialog>
#include <QWidget>

#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

// UIDocumentPickerViewController.delegate is weak. Keep a strong reference for the
// lifetime of the nested QEventLoop, otherwise ARC can free the delegate (especially
// once Qt drains autorelease pools) and Open then does nothing.
static id s_retainedPickerDelegate = nil;

@interface OscarPickerDelegate : NSObject <UIDocumentPickerDelegate>
@property (nonatomic, copy) NSArray<NSURL *> *urls;
@property (nonatomic, assign) QEventLoop *loop;
@property (nonatomic, assign) BOOL startedAccess;
- (void)stopAccess;
@end

@implementation OscarPickerDelegate

- (void)finishPicker:(UIDocumentPickerViewController *)controller
{
    // Quit the Qt event loop only after the picker has gone, so a later coordinated
    // copy is not racing a dismiss animation or a still-presented File Provider panel.
    void (^done)(void) = ^{
        if (self.loop) {
            self.loop->quit();
            self.loop = nullptr;
        }
    };
    if (controller.presentingViewController) {
        [controller.presentingViewController dismissViewControllerAnimated:YES completion:done];
    } else {
        done();
    }
}

- (void)documentPicker:(UIDocumentPickerViewController *)controller didPickDocumentsAtURLs:(NSArray<NSURL *> *)urls
{
    // Hold on to the security-scoped URLs and claim access before the picker is dismissed.
    NSMutableArray<NSURL *> *kept = [NSMutableArray arrayWithCapacity:urls.count];
    for (NSURL *u in urls) {
        NSURL *fileURL = u.filePathURL ?: u;
        [kept addObject:[fileURL copy]];
        if ([fileURL startAccessingSecurityScopedResource])
            self.startedAccess = YES;
    }
    self.urls = kept;
    [self finishPicker:controller];
}

- (void)documentPickerWasCancelled:(UIDocumentPickerViewController *)controller
{
    [self stopAccess];
    self.urls = nil;
    [self finishPicker:controller];
}

- (void)stopAccess
{
    if (!self.startedAccess)
        return;
    for (NSURL *u in self.urls)
        [u stopAccessingSecurityScopedResource];
    self.startedAccess = NO;
}

@end

namespace {

UIViewController *topViewController()
{
    UIWindow *window = nil;
    for (UIScene *scene in UIApplication.sharedApplication.connectedScenes) {
        if (![scene isKindOfClass:UIWindowScene.class])
            continue;
        UIWindowScene *ws = (UIWindowScene *)scene;
        for (UIWindow *w in ws.windows) {
            if (w.isKeyWindow) { window = w; break; }
        }
        if (!window) window = ws.windows.firstObject;
        if (window) break;
    }
    if (!window) {
        for (UIWindow *w in UIApplication.sharedApplication.windows) {
            if (w.isKeyWindow) { window = w; break; }
        }
        if (!window) window = UIApplication.sharedApplication.windows.firstObject;
    }
    UIViewController *vc = window.rootViewController;
    while (vc.presentedViewController)
        vc = vc.presentedViewController;
    return vc;
}

UIViewController *viewControllerForWidget(QWidget *widget)
{
    if (widget) {
        // Qt for iOS: WId is a UIView*. Prefer the window that actually hosts OSCAR,
        // which matters when the app is running as a LiveContainer guest.
        QWidget *top = widget->window() ? widget->window() : widget;
        UIView *view = (__bridge UIView *)reinterpret_cast<void *>(top->winId());
        if (view.window) {
            UIViewController *vc = view.window.rootViewController;
            while (vc.presentedViewController)
                vc = vc.presentedViewController;
            if (vc)
                return vc;
        }
    }
    return topViewController();
}

NSArray<NSURL *> *runPicker(QWidget *parent, NSArray<UTType *> *types, BOOL asCopy)
{
    UIViewController *vc = viewControllerForWidget(parent);
    if (!vc) {
        qWarning() << "OscarMobile: no view controller to present the document picker from";
        return nil;
    }
    UIDocumentPickerViewController *picker =
        [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:types asCopy:asCopy];
    picker.allowsMultipleSelection = NO;
    picker.shouldShowFileExtensions = YES;
    // Full screen is more reliable than a page-sheet popover inside Qt / LiveContainer,
    // and it makes it clearer that Open confirms the highlighted folder, not the folder
    // whose contents you are currently browsing.
    picker.modalPresentationStyle = UIModalPresentationFullScreen;
    // Only the picker's own Open/Cancel buttons may close it: a swipe-down dismissal is not
    // guaranteed to reach the delegate, which would leave the event loop below waiting.
    picker.modalInPresentation = YES;

    OscarPickerDelegate *delegate = [OscarPickerDelegate new];
    picker.delegate = delegate;
    s_retainedPickerDelegate = delegate;    // strong; .delegate is weak

    QEventLoop loop;
    delegate.loop = &loop;
    [vc presentViewController:picker animated:YES completion:nil];
    loop.exec();                            // until the delegate reports a pick or a cancel
    delegate.loop = nullptr;

    NSArray<NSURL *> *urls = delegate.urls;
    // Keep the delegate (and its startAccessing claim) alive until the caller is done
    // with the URLs; pickCardFolder / pickFile clear s_retainedPickerDelegate.
    return urls;
}

void releasePickerDelegate()
{
    OscarPickerDelegate *delegate = s_retainedPickerDelegate;
    s_retainedPickerDelegate = nil;
    [delegate stopAccess];
}

struct CopyResult { int copied = 0; int skipped = 0; int failed = 0; bool ok = true; QString error; };

// Copies srcRoot into destRoot, skipping hidden/system files (.Spotlight-V100, .Trashes,
// System Volume Information...) and files whose copy is already up to date, so importing
// the same card again only copies the new nights.
CopyResult copyTree(NSURL *srcRoot, NSURL *destRoot)
{
    CopyResult r;
    NSFileManager *fm = [NSFileManager new];
    NSError *err = nil;
    if (![fm createDirectoryAtURL:destRoot withIntermediateDirectories:YES attributes:nil error:&err]) {
        r.ok = false;
        r.error = QString::fromNSString(err.localizedDescription);
        return r;
    }
    NSArray *keys = @[NSURLIsDirectoryKey, NSURLFileSizeKey, NSURLContentModificationDateKey];
    // ProducesRelativePathURLs: each URL's relativePath is its path inside srcRoot, which
    // avoids comparing /private/var... and /var... spellings of the same folder.
    NSDirectoryEnumerator *en = [fm enumeratorAtURL:srcRoot
                         includingPropertiesForKeys:keys
                                            options:NSDirectoryEnumerationSkipsHiddenFiles |
                                                    NSDirectoryEnumerationProducesRelativePathURLs
                                       errorHandler:^BOOL(NSURL *url, NSError *error) {
                                           qWarning() << "OscarMobile: cannot read" << QString::fromNSString(url.path)
                                                      << QString::fromNSString(error.localizedDescription);
                                           return YES;  // keep going
                                       }];
    for (NSURL *url in en) {
        @autoreleasepool {
            NSString *rel = url.relativePath;
            while ([rel hasPrefix:@"/"]) rel = [rel substringFromIndex:1];
            if (rel.length == 0 || [rel isEqualToString:@"."]) continue;
            if ([rel hasPrefix:@"System Volume Information"] || [rel hasPrefix:@"$RECYCLE.BIN"]) {
                [en skipDescendants];
                continue;
            }
            NSURL *dest = [destRoot URLByAppendingPathComponent:rel];

            NSNumber *isDir = nil;
            [url getResourceValue:&isDir forKey:NSURLIsDirectoryKey error:nil];
            if (isDir.boolValue) {
                [fm createDirectoryAtURL:dest withIntermediateDirectories:YES attributes:nil error:nil];
                continue;
            }

            NSNumber *srcSize = nil, *dstSize = nil;
            NSDate *srcDate = nil, *dstDate = nil;
            [url getResourceValue:&srcSize forKey:NSURLFileSizeKey error:nil];
            [url getResourceValue:&srcDate forKey:NSURLContentModificationDateKey error:nil];
            if ([fm fileExistsAtPath:dest.path]) {
                [dest getResourceValue:&dstSize forKey:NSURLFileSizeKey error:nil];
                [dest getResourceValue:&dstDate forKey:NSURLContentModificationDateKey error:nil];
                if (dstSize && srcSize && [dstSize isEqualToNumber:srcSize] &&
                    dstDate && srcDate && [dstDate compare:srcDate] != NSOrderedAscending) {
                    r.skipped++;
                    continue;
                }
                [fm removeItemAtURL:dest error:nil];
            }
            NSError *copyErr = nil;
            if ([fm copyItemAtURL:url toURL:dest error:&copyErr]) {
                if (srcDate)
                    [fm setAttributes:@{NSFileModificationDate: srcDate} ofItemAtPath:dest.path error:nil];
                r.copied++;
            } else {
                r.failed++;
                qWarning() << "OscarMobile: copy failed for" << QString::fromNSString(rel)
                           << QString::fromNSString(copyErr.localizedDescription);
            }
        }
    }
    return r;
}

// Document-picker (and USB File Provider) URLs must be read through NSFileCoordinator.
CopyResult copyTreeCoordinated(NSURL *srcRoot, NSURL *destRoot)
{
    __block CopyResult r;
    __block BOOL ran = NO;
    NSError *coordErr = nil;
    NSFileCoordinator *coord = [[NSFileCoordinator alloc] initWithFilePresenter:nil];
    [coord coordinateReadingItemAtURL:srcRoot
                              options:NSFileCoordinatorReadingWithoutChanges
                                error:&coordErr
                           byAccessor:^(NSURL *newURL) {
        ran = YES;
        r = copyTree(newURL, destRoot);
    }];
    if (coordErr) {
        r.ok = false;
        r.error = QString::fromNSString(coordErr.localizedDescription);
        qWarning() << "OscarMobile: NSFileCoordinator:" << r.error;
        return r;
    }
    if (!ran) {
        r.ok = false;
        r.error = QObject::tr("The card could not be read.");
    }
    return r;
}

BOOL urlLooksLikeCard(NSURL *url)
{
    return OscarMobile::looksLikeCpapCard(QString::fromNSString(url.path));
}

// If the user opened DATALOG or SETTINGS, or picked a file inside the card, walk up to
// the folder that actually contains STR.edf / DATALOG / Identification.json. Access is
// often only granted for the picked URL, so we stop as soon as the parent is unreadable.
NSURL *cardRootURL(NSURL *picked)
{
    if (!picked)
        return nil;
    NSURL *url = picked;
    NSNumber *isDir = nil;
    [url getResourceValue:&isDir forKey:NSURLIsDirectoryKey error:nil];
    if (isDir && !isDir.boolValue)
        url = url.URLByDeletingLastPathComponent;

    NSString *name = url.lastPathComponent.uppercaseString;
    if ([name isEqualToString:@"DATALOG"] || [name isEqualToString:@"SETTINGS"] ||
        [name isEqualToString:@"P-SERIES"]) {
        NSURL *parent = url.URLByDeletingLastPathComponent;
        if (parent && parent.path.length > 1 && urlLooksLikeCard(parent))
            url = parent;
    }

    // Walk further up while the parent itself looks like a card (e.g. picked a night
    // folder inside DATALOG, or a dated folder someone nested under the card root).
    for (int i = 0; i < 4; ++i) {
        NSURL *parent = url.URLByDeletingLastPathComponent;
        if (!parent || parent.path.length <= 1 || [parent.path isEqualToString:url.path])
            break;
        if (!urlLooksLikeCard(parent))
            break;
        url = parent;
    }
    return url;
}

} // namespace

namespace OscarMobile {

QString pickCardFolder(QWidget *parent, const QString &title)
{
    Q_UNUSED(title);

    QMessageBox::information(parent, QObject::tr("Find your CPAP data card"),
        QObject::tr("In the file picker, go back until you see the card itself "
                    "(often called NO NAME or Untitled).") + "\n\n" +
        QObject::tr("Tap the card once to highlight it — do not open it — then tap Open.") + "\n\n" +
        QObject::tr("If Open does nothing, you are already inside the card. Tap the back "
                    "arrow, highlight the card, and try Open again."));

    NSMutableArray<UTType *> *types = [NSMutableArray arrayWithObject:UTTypeFolder];
    if (UTTypeVolume)
        [types addObject:UTTypeVolume];
    // asCopy:NO keeps a security-scoped URL to the card (including a USB volume root)
    // so we can copy it ourselves. LiveContainer's "Fix File Picker" may force asCopy:YES;
    // that still works: we then get a local copy and import from there.
    NSArray<NSURL *> *urls = runPicker(parent, types, NO);
    NSURL *src = cardRootURL(urls.firstObject);
    if (!src) {
        releasePickerDelegate();
        return QString();
    }

    const QString docs = documentsPath();
    const QString srcPath = QDir::cleanPath(QString::fromNSString(src.path));
    if (srcPath == docs || srcPath.startsWith(docs + "/")) {
        // Already inside OSCAR's own folder: read it in place, no copy needed.
        releasePickerDelegate();
        return srcPath;
    }

    NSString *name = src.lastPathComponent.length ? src.lastPathComponent : @"SD Card";
    if ([name isEqualToString:@"/"] || [name isEqualToString:@"private"] ||
        [name isEqualToString:@"var"] || [name isEqualToString:@"Volumes"])
        name = @"SD Card";
    QDir().mkpath(importsFolder());
    NSURL *dest = [NSURL fileURLWithPath:importsFolder().toNSString() isDirectory:YES];
    dest = [dest URLByAppendingPathComponent:name isDirectory:YES];

    QProgressDialog progress(QObject::tr("Copying the card's data to the iPad..."), QString(), 0, 0, parent);
    progress.setWindowTitle(QObject::tr("Importing"));
    progress.setWindowModality(Qt::ApplicationModal);
    progress.setMinimumDuration(0);
    progress.show();
    QApplication::processEvents();

    // Access was already claimed in the picker delegate when the URL was security scoped.
    // Claim again only if that did not happen (e.g. asCopy:YES handed back a plain file URL).
    OscarPickerDelegate *delegate = s_retainedPickerDelegate;
    BOOL scopedHere = NO;
    if (!(delegate && delegate.startedAccess))
        scopedHere = [src startAccessingSecurityScopedResource];

    __block CopyResult result;
    QEventLoop loop;
    QEventLoop *loopPtr = &loop;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        result = copyTreeCoordinated(src, dest);
        dispatch_async(dispatch_get_main_queue(), ^{ loopPtr->quit(); });
    });
    loop.exec();
    if (scopedHere)
        [src stopAccessingSecurityScopedResource];
    releasePickerDelegate();
    progress.close();

    qDebug() << "OscarMobile: card copy from" << srcPath << "copied" << result.copied
             << "up to date" << result.skipped << "failed" << result.failed;
    if (!result.ok) {
        QMessageBox::warning(parent, QObject::tr("Import"),
                             QObject::tr("Could not copy the card's data:") + "\n" + result.error);
        return QString();
    }
    if (result.copied + result.skipped == 0) {
        QMessageBox::warning(parent, QObject::tr("Import"),
                             QObject::tr("No files were found in the folder you chose. "
                                         "Go back until you see the card (often NO NAME), "
                                         "tap it once to highlight it, then tap Open. "
                                         "Do not open the card first."));
        return QString();
    }
    if (result.failed > 0) {
        QMessageBox::warning(parent, QObject::tr("Import"),
                             QObject::tr("%1 file(s) could not be copied from the card. "
                                         "The import will continue with the rest.").arg(result.failed));
    }
    return QString::fromNSString(dest.path);
}

QString pickFile(QWidget *parent, const QString &title, const QString &filter)
{
    Q_UNUSED(title); Q_UNUSED(filter);
    // asCopy:YES hands back a private copy in the app's tmp folder: no security scope needed.
    NSArray<NSURL *> *urls = runPicker(parent, @[UTTypeItem], YES);
    NSURL *url = urls.firstObject;
    const QString path = url ? QString::fromNSString(url.path) : QString();
    releasePickerDelegate();
    return path;
}

void shareFile(QWidget *parent, const QString &path)
{
    Q_UNUSED(parent);
    UIViewController *vc = viewControllerForWidget(parent);
    if (!vc) return;
    NSURL *url = [NSURL fileURLWithPath:path.toNSString()];
    UIActivityViewController *share = [[UIActivityViewController alloc] initWithActivityItems:@[url]
                                                                        applicationActivities:nil];
    // On iPad the share sheet is a popover and needs an anchor.
    share.popoverPresentationController.sourceView = vc.view;
    share.popoverPresentationController.sourceRect = CGRectMake(CGRectGetMidX(vc.view.bounds),
                                                                CGRectGetMidY(vc.view.bounds), 1, 1);
    share.popoverPresentationController.permittedArrowDirections = 0;
    [vc presentViewController:share animated:YES completion:nil];
}

} // namespace OscarMobile
