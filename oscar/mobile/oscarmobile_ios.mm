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

@interface OscarPickerDelegate : NSObject <UIDocumentPickerDelegate>
@property (nonatomic, strong) NSArray<NSURL *> *urls;
@property (nonatomic, assign) QEventLoop *loop;
@end

@implementation OscarPickerDelegate
- (void)documentPicker:(UIDocumentPickerViewController *)controller didPickDocumentsAtURLs:(NSArray<NSURL *> *)urls
{
    Q_UNUSED(controller);
    self.urls = urls;
    if (self.loop) self.loop->quit();
}
- (void)documentPickerWasCancelled:(UIDocumentPickerViewController *)controller
{
    Q_UNUSED(controller);
    self.urls = nil;
    if (self.loop) self.loop->quit();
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
    UIViewController *vc = window.rootViewController;
    while (vc.presentedViewController)
        vc = vc.presentedViewController;
    return vc;
}

NSArray<NSURL *> *runPicker(NSArray<UTType *> *types, BOOL asCopy)
{
    UIViewController *vc = topViewController();
    if (!vc) {
        qWarning() << "OscarMobile: no view controller to present the document picker from";
        return nil;
    }
    UIDocumentPickerViewController *picker =
        [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:types asCopy:asCopy];
    picker.allowsMultipleSelection = NO;
    picker.shouldShowFileExtensions = YES;
    // Only the picker's own Open/Cancel buttons may close it: a swipe-down dismissal is not
    // guaranteed to reach the delegate, which would leave the event loop below waiting.
    picker.modalInPresentation = YES;
    OscarPickerDelegate *delegate = [OscarPickerDelegate new];
    picker.delegate = delegate;

    QEventLoop loop;
    delegate.loop = &loop;
    [vc presentViewController:picker animated:YES completion:nil];
    loop.exec();                        // until the delegate reports a pick or a cancel
    delegate.loop = nullptr;
    return delegate.urls;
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

} // namespace

namespace OscarMobile {

QString pickCardFolder(QWidget *parent, const QString &title)
{
    Q_UNUSED(title);
    NSArray<NSURL *> *urls = runPicker(@[UTTypeFolder], NO);
    NSURL *src = urls.firstObject;
    if (!src)
        return QString();

    const QString docs = documentsPath();
    const QString srcPath = QDir::cleanPath(QString::fromNSString(src.path));
    if (srcPath == docs || srcPath.startsWith(docs + "/")) {
        // Already inside OSCAR's own folder: read it in place, no copy needed.
        return srcPath;
    }

    NSString *name = src.lastPathComponent.length ? src.lastPathComponent : @"SD Card";
    QDir().mkpath(importsFolder());
    NSURL *dest = [NSURL fileURLWithPath:importsFolder().toNSString() isDirectory:YES];
    dest = [dest URLByAppendingPathComponent:name isDirectory:YES];

    QProgressDialog progress(QObject::tr("Copying the card's data to the iPad..."), QString(), 0, 0, parent);
    progress.setWindowTitle(QObject::tr("Importing"));
    progress.setWindowModality(Qt::ApplicationModal);
    progress.setMinimumDuration(0);
    progress.show();

    // The picked URL is security scoped: access must be claimed before reading it.
    const BOOL scoped = [src startAccessingSecurityScopedResource];
    __block CopyResult result;
    QEventLoop loop;
    QEventLoop *loopPtr = &loop;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        result = copyTree(src, dest);
        dispatch_async(dispatch_get_main_queue(), ^{ loopPtr->quit(); });
    });
    loop.exec();
    if (scoped)
        [src stopAccessingSecurityScopedResource];
    progress.close();

    qDebug() << "OscarMobile: card copy from" << srcPath << "copied" << result.copied
             << "up to date" << result.skipped << "failed" << result.failed;
    if (!result.ok) {
        QMessageBox::warning(parent, QObject::tr("Import"),
                             QObject::tr("Could not copy the card's data:") + "\n" + result.error);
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
    Q_UNUSED(parent); Q_UNUSED(title); Q_UNUSED(filter);
    // asCopy:YES hands back a private copy in the app's tmp folder: no security scope needed.
    NSArray<NSURL *> *urls = runPicker(@[UTTypeItem], YES);
    NSURL *url = urls.firstObject;
    return url ? QString::fromNSString(url.path) : QString();
}

void shareFile(QWidget *parent, const QString &path)
{
    Q_UNUSED(parent);
    UIViewController *vc = topViewController();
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
