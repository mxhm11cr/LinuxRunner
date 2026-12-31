//
//  ScrollbarView.h
//  iSH
//
//  Created by Theodore Dubois on 9/2/19.
//

#import <UIKit/UIKit.h>

NS_ASSUME_NONNULL_BEGIN

@interface ScrollbarView : UIScrollView

@property (nonatomic, nullable) UIView *contentView;
// YES while a size change (keyboard, rotation) may move contentOffset by itself.
@property (nonatomic, readonly) BOOL resizing;

@end

NS_ASSUME_NONNULL_END
