#include "../inc/SlideLayout.h"

namespace {
QColor parseShadowColorOrDefault(const QJsonObject& obj, QLatin1String key) {
    if (obj.contains(key)) {
        const QColor c(obj[key].toString());
        if (c.isValid()) {
            return c;
        }
    }
    return QColor(0, 0, 0, 200);
}
} // namespace

SlideLayout::SlideLayout()
    : name("New Layout")
    , width(1920)
    , height(1080)
    , backgroundColor(Qt::black)
    , allowDeckBackground(true)
    , hasMainText(true)
    , textBounds(100, 100, 1720, 880)
    , fontFamily("Arial")
    , fontSize(72)
    , fontColor(Qt::white)
    , isBold(false)
    , isItalic(false)
    , allCaps(false)
    , alignment(Qt::AlignCenter)
    , mainTextZOrder(1)
    , mainTextLocked(false)
    , shadowEnabled(false)
    , shadowColor(0, 0, 0, 200)
    , shadowBlur(8)
    , shadowOffsetX(3)
    , shadowOffsetY(3)
    , hasNextText(false)
    , nextTextBounds(100, 800, 1720, 200)
    , nextFontFamily("Arial")
    , nextFontSize(48)
    , nextFontColor(QColor(Qt::gray))
    , nextIsBold(false)
    , nextIsItalic(false)
    , nextAllCaps(false)
    , nextAlignment(Qt::AlignCenter)
    , nextTextZOrder(2)
    , nextTextLocked(false)
    , nextShadowEnabled(false)
    , nextShadowColor(0, 0, 0, 200)
    , nextShadowBlur(8)
    , nextShadowOffsetX(3)
    , nextShadowOffsetY(3)
    , hasSlideImage(false)
    , slideImageBounds(0, 0, 1920, 1080)
    , slideImageFitMode("fit")
    , slideImageCornerRadius(0)
    , slideImageBorderWidth(0)
    , slideImageBorderColor(Qt::white)
    , slideImageZOrder(0)
    , slideImageLocked(false)
{
}

QJsonObject SlideLayoutTimer::toJson() const {
    QJsonObject json;
    json["timerId"] = timerId;
    
    QJsonObject boundsObj;
    boundsObj["x"] = bounds.x();
    boundsObj["y"] = bounds.y();
    boundsObj["width"] = bounds.width();
    boundsObj["height"] = bounds.height();
    json["bounds"] = boundsObj;

    json["fontFamily"] = fontFamily;
    json["fontSize"] = fontSize;
    json["fontColor"] = fontColor.name(QColor::HexArgb);
    json["isBold"] = isBold;
    json["isItalic"] = isItalic;
    json["alignment"] = static_cast<int>(alignment);
    json["zOrder"] = zOrder;
    json["locked"] = locked;
    json["shadowEnabled"] = shadowEnabled;
    json["shadowColor"] = shadowColor.name(QColor::HexArgb);
    json["shadowBlur"] = shadowBlur;
    json["shadowOffsetX"] = shadowOffsetX;
    json["shadowOffsetY"] = shadowOffsetY;
    
    return json;
}

SlideLayoutTimer SlideLayoutTimer::fromJson(const QJsonObject& json) {
    SlideLayoutTimer timer;
    timer.timerId = json["timerId"].toString();
    
    if (json.contains("bounds")) {
        QJsonObject boundsObj = json["bounds"].toObject();
        timer.bounds = QRect(
            boundsObj["x"].toInt(),
            boundsObj["y"].toInt(),
            boundsObj["width"].toInt(),
            boundsObj["height"].toInt()
        );
    }
    
    timer.fontFamily = json["fontFamily"].toString("Arial");
    timer.fontSize = json["fontSize"].toInt(72);
    timer.fontColor = QColor(json["fontColor"].toString("#FFFFFF"));
    timer.isBold = json["isBold"].toBool(false);
    timer.isItalic = json["isItalic"].toBool(false);
    timer.alignment = static_cast<Qt::Alignment>(json["alignment"].toInt(Qt::AlignCenter));
    timer.zOrder = json["zOrder"].toInt(10);
    timer.locked = json["locked"].toBool(false);
    timer.shadowEnabled = json["shadowEnabled"].toBool(false);
    timer.shadowColor = parseShadowColorOrDefault(json, QLatin1String("shadowColor"));
    timer.shadowBlur = qBound(0, json["shadowBlur"].toInt(8), 100);
    timer.shadowOffsetX = qBound(-200, json["shadowOffsetX"].toInt(3), 200);
    timer.shadowOffsetY = qBound(-200, json["shadowOffsetY"].toInt(3), 200);
    
    return timer;
}

QJsonObject SlideLayoutElement::toJson() const {
    QJsonObject json;
    json["elementId"] = elementId;
    
    QJsonObject boundsObj;
    boundsObj["x"] = bounds.x();
    boundsObj["y"] = bounds.y();
    boundsObj["width"] = bounds.width();
    boundsObj["height"] = bounds.height();
    json["bounds"] = boundsObj;

    json["fontFamily"] = fontFamily;
    json["fontSize"] = fontSize;
    json["fontColor"] = fontColor.name(QColor::HexArgb);
    json["isBold"] = isBold;
    json["isItalic"] = isItalic;
    json["allCaps"] = allCaps;
    json["alignment"] = static_cast<int>(alignment);
    json["zOrder"] = zOrder;
    json["locked"] = locked;
    json["shadowEnabled"] = shadowEnabled;
    json["shadowColor"] = shadowColor.name(QColor::HexArgb);
    json["shadowBlur"] = shadowBlur;
    json["shadowOffsetX"] = shadowOffsetX;
    json["shadowOffsetY"] = shadowOffsetY;
    
    return json;
}

SlideLayoutElement SlideLayoutElement::fromJson(const QJsonObject& json) {
    SlideLayoutElement element;
    element.elementId = json["elementId"].toString();
    
    if (json.contains("bounds")) {
        QJsonObject boundsObj = json["bounds"].toObject();
        element.bounds = QRect(
            boundsObj["x"].toInt(),
            boundsObj["y"].toInt(),
            boundsObj["width"].toInt(),
            boundsObj["height"].toInt()
        );
    }
    
    element.fontFamily = json["fontFamily"].toString("Arial");
    element.fontSize = json["fontSize"].toInt(72);
    element.fontColor = QColor(json["fontColor"].toString("#FFFFFF"));
    element.isBold = json["isBold"].toBool(false);
    element.isItalic = json["isItalic"].toBool(false);
    element.allCaps = json["allCaps"].toBool(false);
    element.alignment = static_cast<Qt::Alignment>(json["alignment"].toInt(Qt::AlignCenter));
    element.zOrder = json["zOrder"].toInt(11);
    element.locked = json["locked"].toBool(false);
    element.shadowEnabled = json["shadowEnabled"].toBool(false);
    element.shadowColor = parseShadowColorOrDefault(json, QLatin1String("shadowColor"));
    element.shadowBlur = qBound(0, json["shadowBlur"].toInt(8), 100);
    element.shadowOffsetX = qBound(-200, json["shadowOffsetX"].toInt(3), 200);
    element.shadowOffsetY = qBound(-200, json["shadowOffsetY"].toInt(3), 200);
    
    return element;
}

QJsonObject SlideLayout::toJson() const {
    QJsonObject json;
    json["name"] = name;
    json["width"] = width;
    json["height"] = height;
    json["backgroundColor"] = backgroundColor.name(QColor::HexArgb);
    json["backgroundImage"] = backgroundImage;
    json["allowDeckBackground"] = allowDeckBackground;
    
    json["hasMainText"] = hasMainText;
    json["mainTextZOrder"] = mainTextZOrder;
    json["mainTextLocked"] = mainTextLocked;

    QJsonObject bounds;
    bounds["x"] = textBounds.x();
    bounds["y"] = textBounds.y();
    bounds["width"] = textBounds.width();
    bounds["height"] = textBounds.height();
    json["textBounds"] = bounds;

    QJsonObject font;
    font["family"] = fontFamily;
    font["size"] = fontSize;
    font["color"] = fontColor.name(QColor::HexArgb);
    font["bold"] = isBold;
    font["italic"] = isItalic;
    font["allCaps"] = allCaps;
    json["font"] = font;

    json["alignment"] = static_cast<int>(alignment);
    json["shadowEnabled"] = shadowEnabled;
    json["shadowColor"] = shadowColor.name(QColor::HexArgb);
    json["shadowBlur"] = shadowBlur;
    json["shadowOffsetX"] = shadowOffsetX;
    json["shadowOffsetY"] = shadowOffsetY;
    
    json["hasNextText"] = hasNextText;
    json["nextTextZOrder"] = nextTextZOrder;
    json["nextTextLocked"] = nextTextLocked;

    QJsonObject nBounds;
    nBounds["x"] = nextTextBounds.x();
    nBounds["y"] = nextTextBounds.y();
    nBounds["width"] = nextTextBounds.width();
    nBounds["height"] = nextTextBounds.height();
    json["nextTextBounds"] = nBounds;

    QJsonObject nFont;
    nFont["family"] = nextFontFamily;
    nFont["size"] = nextFontSize;
    nFont["color"] = nextFontColor.name(QColor::HexArgb);
    nFont["bold"] = nextIsBold;
    nFont["italic"] = nextIsItalic;
    nFont["allCaps"] = nextAllCaps;
    json["nextFont"] = nFont;
    
    json["nextIsItalic"] = nextIsItalic;
    json["nextAllCaps"] = nextAllCaps;
    json["nextAlignment"] = static_cast<int>(nextAlignment);
    json["nextShadowEnabled"] = nextShadowEnabled;
    json["nextShadowColor"] = nextShadowColor.name(QColor::HexArgb);
    json["nextShadowBlur"] = nextShadowBlur;
    json["nextShadowOffsetX"] = nextShadowOffsetX;
    json["nextShadowOffsetY"] = nextShadowOffsetY;

    json["hasSlideImage"] = hasSlideImage;
    QJsonObject imgBounds;
    imgBounds["x"] = slideImageBounds.x();
    imgBounds["y"] = slideImageBounds.y();
    imgBounds["width"] = slideImageBounds.width();
    imgBounds["height"] = slideImageBounds.height();
    json["slideImageBounds"] = imgBounds;
    json["slideImageFitMode"] = slideImageFitMode;
    json["slideImageCornerRadius"] = slideImageCornerRadius;
    json["slideImageBorderWidth"] = slideImageBorderWidth;
    json["slideImageBorderColor"] = slideImageBorderColor.name(QColor::HexArgb);
    json["slideImageZOrder"] = slideImageZOrder;
    json["slideImageLocked"] = slideImageLocked;

    QJsonArray timersArr;
    for (const auto& timer : timers) {
        timersArr.append(timer.toJson());
    }
    json["timers"] = timersArr;

    QJsonArray customElementsArr;
    for (const auto& element : customElements) {
        customElementsArr.append(element.toJson());
    }
    json["customElements"] = customElementsArr;

    return json;
}

SlideLayout SlideLayout::fromJson(const QJsonObject& json) {
    SlideLayout layout;
    layout.name = json["name"].toString("New Layout");
    layout.width = json["width"].toInt(1920);
    layout.height = json["height"].toInt(1080);
    layout.backgroundColor = QColor(json["backgroundColor"].toString("#000000"));
    layout.backgroundImage = json["backgroundImage"].toString("");
    if (json.contains("allowDeckBackground")) {
        layout.allowDeckBackground = json["allowDeckBackground"].toBool(true);
    } else {
        layout.allowDeckBackground =
            (layout.name.compare(QLatin1String("StageDefault"), Qt::CaseInsensitive) != 0);
    }

    layout.hasMainText = json["hasMainText"].toBool(true);
    layout.mainTextZOrder = json["mainTextZOrder"].toInt(1);
    layout.mainTextLocked = json["mainTextLocked"].toBool(false);

    if (json.contains("textBounds") && json["textBounds"].isObject()) {
        QJsonObject bounds = json["textBounds"].toObject();
        layout.textBounds = QRect(bounds["x"].toInt(0), bounds["y"].toInt(0),
                                  bounds["width"].toInt(1920), bounds["height"].toInt(1080));
    }

    if (json.contains("font") && json["font"].isObject()) {
        QJsonObject font = json["font"].toObject();
        layout.fontFamily = font["family"].toString("Bebas Neue");
        layout.fontSize = font["size"].toInt(90);
        layout.fontColor = QColor(font["color"].toString("#ffffff"));
        layout.isBold = font["bold"].toBool(false);
        layout.isItalic = font["italic"].toBool(false);
        layout.allCaps = font["allCaps"].toBool(false);
    }

    if (json.contains("alignment")) {
        layout.alignment = static_cast<Qt::Alignment>(json["alignment"].toInt(static_cast<int>(Qt::AlignCenter)));
    }
    layout.shadowEnabled = json["shadowEnabled"].toBool(false);
    layout.shadowColor = parseShadowColorOrDefault(json, QLatin1String("shadowColor"));
    layout.shadowBlur = qBound(0, json["shadowBlur"].toInt(8), 100);
    layout.shadowOffsetX = qBound(-200, json["shadowOffsetX"].toInt(3), 200);
    layout.shadowOffsetY = qBound(-200, json["shadowOffsetY"].toInt(3), 200);
    
    layout.hasNextText = json["hasNextText"].toBool(false);
    layout.nextTextZOrder = json["nextTextZOrder"].toInt(2);
    layout.nextTextLocked = json["nextTextLocked"].toBool(false);

    if (json.contains("nextTextBounds") && json["nextTextBounds"].isObject()) {
        QJsonObject bounds = json["nextTextBounds"].toObject();
        layout.nextTextBounds = QRect(bounds["x"].toInt(0), bounds["y"].toInt(0),
                                  bounds["width"].toInt(1920), bounds["height"].toInt(1080));
    }

    if (json.contains("nextFont") && json["nextFont"].isObject()) {
        QJsonObject font = json["nextFont"].toObject();
        layout.nextFontFamily = font["family"].toString("Bebas Neue");
        layout.nextFontSize = font["size"].toInt(70);
        layout.nextFontColor = QColor(font["color"].toString("#ffa500"));
        layout.nextIsBold = font["bold"].toBool(false);
        layout.nextIsItalic = font["italic"].toBool(false);
        layout.nextAllCaps = font["allCaps"].toBool(false);
    }

    if (json.contains("nextAlignment")) {
        layout.nextAlignment = static_cast<Qt::Alignment>(json["nextAlignment"].toInt(static_cast<int>(Qt::AlignCenter)));
    }
    layout.nextShadowEnabled = json["nextShadowEnabled"].toBool(false);
    layout.nextShadowColor = parseShadowColorOrDefault(json, QLatin1String("nextShadowColor"));
    layout.nextShadowBlur = qBound(0, json["nextShadowBlur"].toInt(8), 100);
    layout.nextShadowOffsetX = qBound(-200, json["nextShadowOffsetX"].toInt(3), 200);
    layout.nextShadowOffsetY = qBound(-200, json["nextShadowOffsetY"].toInt(3), 200);

    layout.hasSlideImage = json["hasSlideImage"].toBool(false);
    if (json.contains("slideImageBounds") && json["slideImageBounds"].isObject()) {
        QJsonObject ib = json["slideImageBounds"].toObject();
        layout.slideImageBounds = QRect(ib["x"].toInt(0), ib["y"].toInt(0),
                                        ib["width"].toInt(layout.width), ib["height"].toInt(layout.height));
    } else {
        layout.slideImageBounds = QRect(0, 0, layout.width, layout.height);
    }
    const QString fitMode = json["slideImageFitMode"].toString("fit");
    if (fitMode == "fit" || fitMode == "fill" || fitMode == "stretch") {
        layout.slideImageFitMode = fitMode;
    } else {
        layout.slideImageFitMode = "fit";
    }
    layout.slideImageCornerRadius = qMax(0, json["slideImageCornerRadius"].toInt(0));
    layout.slideImageBorderWidth = qMax(0, json["slideImageBorderWidth"].toInt(0));
    layout.slideImageBorderColor = QColor(json["slideImageBorderColor"].toString("#ffffffff"));
    if (!layout.slideImageBorderColor.isValid()) {
        layout.slideImageBorderColor = Qt::white;
    }
    layout.slideImageZOrder = json["slideImageZOrder"].toInt(0);
    layout.slideImageLocked = json["slideImageLocked"].toBool(false);

    if (json.contains("timers")) {
        QJsonArray timersArr = json["timers"].toArray();
        for (const QJsonValue& val : timersArr) {
            layout.timers.append(SlideLayoutTimer::fromJson(val.toObject()));
        }
    }

    if (json.contains("customElements")) {
        QJsonArray elementsArr = json["customElements"].toArray();
        for (const QJsonValue& val : elementsArr) {
            layout.customElements.append(SlideLayoutElement::fromJson(val.toObject()));
        }
    }

    return layout;
}
