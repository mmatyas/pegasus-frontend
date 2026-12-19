// Pegasus Frontend
// Copyright (C) 2026  Giorgio Longobardo
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program. If not, see <http://www.gnu.org/licenses/>.


#pragma once

#include <QImage>
#include <QObject>
#include <QSize>
#include <memory>

class QQuickItem;
class QQuickWindow;


namespace model {

/// Renders a Qt Quick scene offscreen and reads the result back into a QImage.
///
/// This is the only part of the secondary screen support that depends on
/// how Qt Quick renders, and it is the only one that differs between Qt versions:
///
/// - Qt 5: Qt Quick renders only through OpenGL, so this class has to provide
///   the OpenGL context, an offscreen surface and a framebuffer object.
/// - Qt 6 (6.6+): QQuickRenderControl sets up the graphics API that Qt Quick
///   uses anyway (OpenGL, Vulkan, Metal, Direct3D) through the RHI; this class
///   only provides a texture as the render target and reads it back.
///   No OpenGL specific code is involved.
class SecondaryScreenRenderer : public QObject {
    Q_OBJECT

public:
    explicit SecondaryScreenRenderer(QObject* parent = nullptr);
    ~SecondaryScreenRenderer() override;

    /// Sets up the offscreen window and the graphics resources.
    bool create(const QSize& size);
    /// The window to place the QML items into, and to send input events to.
    /// Valid after a successful create().
    QQuickWindow* window() const;
    /// Takes ownership of the item and places it into the window.
    /// It is destroyed together with the renderer.
    void setContent(QQuickItem* item);
    /// Renders a frame. Returns a null image on failure. The image is always
    /// top-down and in Format_RGBA8888_Premultiplied (byte order R,G,B,A).
    QImage render();

    static bool isSupported();

signals:
    /// The scene has changed, a new frame should be rendered.
    void updateRequested();

private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace model
