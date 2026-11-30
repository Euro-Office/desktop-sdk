/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#include <gtest/gtest.h>
#include <QColor>
#include <QImage>
#include "posterframe.h"

// Which frame becomes the poster of an inserted video
// (qt_wrapper/src/posterframe.h, used by QMediaPoster::Grab).

namespace {

QImage Frame(int gray, int width = 640, int height = 360)
{
    QImage image(width, height, QImage::Format_RGB32);
    image.fill(QColor(gray, gray, gray));
    return image;
}

// frame n of a 25 fps video, in microseconds
qint64 At(int n)
{
    return (qint64)n * 40000;
}

}

TEST(PosterFrame, AverageGrayOfUniformImage)
{
    EXPECT_EQ(CPosterFramePicker::AverageGray(Frame(0)), 0);
    EXPECT_EQ(CPosterFramePicker::AverageGray(Frame(200)), 200);
}

// Half white, half black: the samples cover the whole image
TEST(PosterFrame, AverageGraySamplesWholeImage)
{
    QImage image = Frame(0);
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width() / 2; ++x)
            image.setPixel(x, y, qRgb(255, 255, 255));
    EXPECT_NEAR(CPosterFramePicker::AverageGray(image), 127, 1);
}

// Videos often start black (fade in): the first frame that isn't is used
TEST(PosterFrame, SkipsBlackFramesAtStart)
{
    CPosterFramePicker picker;
    EXPECT_FALSE(picker.AddFrame(Frame(0), At(0)));
    EXPECT_FALSE(picker.AddFrame(Frame(10), At(1)));
    EXPECT_TRUE(picker.AddFrame(Frame(120), At(2)));

    QImage poster = picker.Poster();
    ASSERT_FALSE(poster.isNull());
    EXPECT_EQ(CPosterFramePicker::AverageGray(poster), 120);
}

TEST(PosterFrame, FirstFrameWinsWhenNotBlack)
{
    CPosterFramePicker picker;
    EXPECT_TRUE(picker.AddFrame(Frame(CPosterFramePicker::c_nDarkLevel), At(0)));
}

// A dark video: after the first seconds the brightest frame seen is used
TEST(PosterFrame, DarkVideoGivesBrightestFrameAfterSearchTime)
{
    CPosterFramePicker picker;
    EXPECT_FALSE(picker.AddFrame(Frame(5), At(0)));
    EXPECT_FALSE(picker.AddFrame(Frame(15), At(1)));
    EXPECT_FALSE(picker.AddFrame(Frame(8), At(2)));
    EXPECT_TRUE(picker.AddFrame(Frame(3), CPosterFramePicker::c_nSearchUs));

    EXPECT_EQ(CPosterFramePicker::AverageGray(picker.Poster()), 15);
}

// Frames without usable timestamps: the search ends after a number of frames
TEST(PosterFrame, SearchEndsAfterFrameCount)
{
    CPosterFramePicker picker;
    for (int i = 1; i < CPosterFramePicker::c_nSearchFrames; ++i)
        ASSERT_FALSE(picker.AddFrame(Frame(1), 0)) << "frame " << i;
    EXPECT_TRUE(picker.AddFrame(Frame(1), 0));
}

// A frame that couldn't be converted counts for nothing
TEST(PosterFrame, IgnoresNullFrames)
{
    CPosterFramePicker picker;
    EXPECT_FALSE(picker.AddFrame(QImage(), At(0)));
    EXPECT_TRUE(picker.Poster().isNull());
}

// The poster keeps the video's size, so the editor gets its aspect ratio
TEST(PosterFrame, PosterKeepsVideoSize)
{
    CPosterFramePicker picker;
    picker.AddFrame(Frame(100, 640, 360), At(0));
    QImage poster = picker.Poster();
    EXPECT_EQ(poster.size(), QSize(640, 360));
    EXPECT_EQ(poster.format(), QImage::Format_RGB888);
}

// Very large frames are scaled down, keeping the aspect ratio
TEST(PosterFrame, LargePosterIsScaledDown)
{
    CPosterFramePicker picker;
    picker.AddFrame(Frame(100, 3840, 2160), At(0));
    EXPECT_EQ(picker.Poster().size(), QSize(1920, 1080));

    CPosterFramePicker portrait;
    portrait.AddFrame(Frame(100, 1080, 2400), At(0));
    EXPECT_EQ(portrait.Poster().size(), QSize(864, 1920));
}
