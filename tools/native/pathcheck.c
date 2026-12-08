#include "../../src/dcomp/src/path_ops.h"
#include <stdio.h>

int main(void)
{
    ID2D1Factory *factory = NULL;
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &IID_ID2D1Factory, NULL, (void **)&factory))) {
        return 1;
    }
    D2D1_ELLIPSE circle = {{0, 0}, 20, 20};
    ID2D1EllipseGeometry *ellipse = NULL;
    if (FAILED(ID2D1Factory_CreateEllipseGeometry(factory, &circle, &ellipse))) {
        return 2;
    }
    const float starts[] = {0, 0.95f}, spans[] = {0.25f, 0.1f};
    for (int index = 0; index < 2; index++) {
        ID2D1PathGeometry *portion = path_trim(factory, (ID2D1Geometry *)ellipse, starts[index], spans[index]);
        float measured = 0, expected = 125.66371f * spans[index];
        if (!portion ||
            FAILED(((ID2D1Geometry *)portion)
                           ->lpVtbl->ComputeLength((ID2D1Geometry *)portion, NULL, 0.05f, &measured)) ||
            fabsf(measured - expected) > 0.2f) {
            return 3 + index;
        }
        printf("arc %.2f expected %.2f\n", measured, expected);
        ID2D1PathGeometry_Release(portion);
    }
    D2D1_RECT_F first = {0, 0, 10, 10}, last = {20, 40, 30, 50}, bounds;
    ID2D1RectangleGeometry *from = NULL, *to = NULL;
    if (FAILED(ID2D1Factory_CreateRectangleGeometry(factory, &first, &from)) ||
        FAILED(ID2D1Factory_CreateRectangleGeometry(factory, &last, &to))) {
        return 5;
    }
    ID2D1PathGeometry *middle = path_morph(factory, (ID2D1Geometry *)from, (ID2D1Geometry *)to, 0.5f);
    if (!middle || FAILED(ID2D1Geometry_GetBounds((ID2D1Geometry *)middle, NULL, &bounds)) || bounds.left != 10 ||
        bounds.top != 20 || bounds.right != 20 || bounds.bottom != 30) {
        return 6;
    }
    printf("midpoint bounds %.0f %.0f %.0f %.0f\n", bounds.left, bounds.top, bounds.right, bounds.bottom);
    ID2D1PathGeometry_Release(middle);
    ID2D1RectangleGeometry_Release(from);
    ID2D1RectangleGeometry_Release(to);
    ID2D1EllipseGeometry_Release(ellipse);
    ID2D1Factory_Release(factory);
    return 0;
}
