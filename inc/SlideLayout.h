#pragma once

#include <QString>
#include <QColor>
#include <QString>
#include <QRect>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonDocument>

#include <QJsonDocument>
#include <QList>

struct SlideLayoutTimer {
    QString timerId; // The ID of the timer this element binds to
    QRect bounds;
    QString fontFamily;
    int fontSize = 72;
    QColor fontColor = Qt::white;
    bool isBold = false;
    bool isItalic = false;
    Qt::Alignment alignment = Qt::AlignCenter;
    int zOrder = 10;
    bool locked = false;
    bool shadowEnabled = false;
    QColor shadowColor = QColor(0, 0, 0, 200);
    int shadowBlur = 8;
    int shadowOffsetX = 3;
    int shadowOffsetY = 3;
    
    QJsonObject toJson() const;
    static SlideLayoutTimer fromJson(const QJsonObject& json);
};

struct SlideLayoutElement {
    QString elementId;
    QRect bounds;
    QString fontFamily;
    int fontSize = 72;
    QColor fontColor = Qt::white;
    bool isBold = false;
    bool isItalic = false;
    bool allCaps = false;
    Qt::Alignment alignment = Qt::AlignCenter;
    int zOrder = 11;
    bool locked = false;
    bool shadowEnabled = false;
    QColor shadowColor = QColor(0, 0, 0, 200);
    int shadowBlur = 8;
    int shadowOffsetX = 3;
    int shadowOffsetY = 3;
    
    QJsonObject toJson() const;
    static SlideLayoutElement fromJson(const QJsonObject& json);
};

class SlideLayout {
public:
    SlideLayout();
    ~SlideLayout() = default;

    QString name;
    int width;
    int height;
    QColor backgroundColor;
    QString backgroundImage;
    bool allowDeckBackground;
    
    // Main text attributes
    bool hasMainText;
    QRect textBounds;
    QString fontFamily;
    int fontSize;
    QColor fontColor;
    bool isBold;
    bool isItalic;
    bool allCaps;
    Qt::Alignment alignment;
    int mainTextZOrder;
    bool mainTextLocked;
    bool shadowEnabled;
    QColor shadowColor;
    int shadowBlur;
    int shadowOffsetX;
    int shadowOffsetY;

    // Next text attributes
    bool hasNextText;
    QRect nextTextBounds;
    QString nextFontFamily;
    int nextFontSize;
    QColor nextFontColor;
    bool nextIsBold;
    bool nextIsItalic;
    bool nextAllCaps;
    Qt::Alignment nextAlignment;
    int nextTextZOrder;
    bool nextTextLocked;
    bool nextShadowEnabled;
    QColor nextShadowColor;
    int nextShadowBlur;
    int nextShadowOffsetX;
    int nextShadowOffsetY;

    // Slide Image bounding box attributes
    bool hasSlideImage;
    QRect slideImageBounds;
    QString slideImageFitMode; // "fit", "fill", "stretch"
    int slideImageCornerRadius;
    int slideImageBorderWidth;
    QColor slideImageBorderColor;
    int slideImageZOrder;
    bool slideImageLocked;

    QList<SlideLayoutTimer> timers;
    QList<SlideLayoutElement> customElements;

    QJsonObject toJson() const;
    static SlideLayout fromJson(const QJsonObject& json);
};
