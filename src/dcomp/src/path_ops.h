#pragma once
#include <d2d1.h>
#include <stdlib.h>
#include <math.h>

typedef struct PathOp {
    int kind, flag;
    D2D1_POINT_2F point[3];
} PathOp;
typedef struct PathRecorder {
    ID2D1SimplifiedGeometrySink sink;
    PathOp *ops;
    size_t count, capacity;
    HRESULT status;
} PathRecorder;

static PathOp *path_op(ID2D1SimplifiedGeometrySink *sink, int kind, int flag)
{
    PathRecorder *rec = (PathRecorder *)sink;
    if (FAILED(rec->status)) {
        return NULL;
    }
    if (rec->count == rec->capacity) {
        size_t capacity = rec->capacity ? rec->capacity * 2 : 32;
        PathOp *ops = realloc(rec->ops, capacity * sizeof *ops);
        if (!ops) {
            rec->status = E_OUTOFMEMORY;
            return NULL;
        }
        rec->ops = ops;
        rec->capacity = capacity;
    }
    PathOp *op = &rec->ops[rec->count++];
    *op = (PathOp){kind, flag};
    return op;
}
static HRESULT WINAPI rec_query(IUnknown *self, REFIID iid, void **out)
{
    if (!out) {
        return E_POINTER;
    }
    *out = NULL;
    if (!IsEqualIID(iid, &IID_IUnknown) && !IsEqualIID(iid, &IID_ID2D1SimplifiedGeometrySink)) {
        return E_NOINTERFACE;
    }
    *out = self;
    return S_OK;
}
static ULONG WINAPI rec_ref(IUnknown *self)
{
    return 1;
}
static void WINAPI rec_fill(ID2D1SimplifiedGeometrySink *sink, D2D1_FILL_MODE mode)
{
    path_op(sink, 0, mode);
}
static void WINAPI rec_flags(ID2D1SimplifiedGeometrySink *sink, D2D1_PATH_SEGMENT flags)
{
    path_op(sink, 1, flags);
}
static void WINAPI rec_begin(ID2D1SimplifiedGeometrySink *sink, D2D1_POINT_2F start, D2D1_FIGURE_BEGIN begin)
{
    PathOp *op = path_op(sink, 2, begin);
    if (op) {
        op->point[0] = start;
    }
}
static void WINAPI rec_lines(ID2D1SimplifiedGeometrySink *sink, const D2D1_POINT_2F *points, UINT count)
{
    while (count--) {
        PathOp *op = path_op(sink, 3, 0);
        if (op) {
            op->point[0] = *points;
        }
        points++;
    }
}
static void WINAPI rec_curves(ID2D1SimplifiedGeometrySink *sink, const D2D1_BEZIER_SEGMENT *curves, UINT count)
{
    while (count--) {
        PathOp *op = path_op(sink, 4, 0);
        if (op) {
            op->point[0] = curves->point1;
            op->point[1] = curves->point2;
            op->point[2] = curves->point3;
        }
        curves++;
    }
}
static void WINAPI rec_end(ID2D1SimplifiedGeometrySink *sink, D2D1_FIGURE_END end)
{
    path_op(sink, 5, end);
}
static HRESULT WINAPI rec_close(ID2D1SimplifiedGeometrySink *sink)
{
    return ((PathRecorder *)sink)->status;
}
static const ID2D1SimplifiedGeometrySinkVtbl rec_table = {
        {rec_query, rec_ref, rec_ref}, rec_fill, rec_flags, rec_begin, rec_lines, rec_curves, rec_end, rec_close};
static HRESULT path_record(ID2D1Geometry *geometry, PathRecorder *rec, D2D1_GEOMETRY_SIMPLIFICATION_OPTION option)
{
    rec->sink.lpVtbl = &rec_table;
    HRESULT hr = geometry->lpVtbl->Simplify(geometry, option, NULL, 0.05f, &rec->sink);
    return FAILED(hr) ? hr : rec->status;
}
static D2D1_POINT_2F path_lerp(D2D1_POINT_2F from, D2D1_POINT_2F to, float progress)
{
    return (D2D1_POINT_2F){from.x + (to.x - from.x) * progress, from.y + (to.y - from.y) * progress};
}
static ID2D1PathGeometry *path_morph(ID2D1Factory *factory, ID2D1Geometry *from, ID2D1Geometry *to, float progress)
{
    PathRecorder left = {0}, right = {0};
    ID2D1PathGeometry *path = NULL;
    ID2D1GeometrySink *sink = NULL;
    if (FAILED(path_record(from, &left, D2D1_GEOMETRY_SIMPLIFICATION_OPTION_CUBICS_AND_LINES)) ||
        FAILED(path_record(to, &right, D2D1_GEOMETRY_SIMPLIFICATION_OPTION_CUBICS_AND_LINES)) ||
        left.count != right.count) {
        goto done;
    }
    for (size_t index = 0; index < left.count; index++) {
        if (left.ops[index].kind != right.ops[index].kind || left.ops[index].flag != right.ops[index].flag) {
            goto done;
        }
    }
    if (FAILED(ID2D1Factory_CreatePathGeometry(factory, &path))) {
        goto done;
    }
    if (FAILED(ID2D1PathGeometry_Open(path, &sink))) {
        goto failed;
    }
    for (size_t index = 0; index < left.count; index++) {
        PathOp op = left.ops[index];
        for (int pt = 0; pt < 3; pt++) {
            op.point[pt] = path_lerp(op.point[pt], right.ops[index].point[pt], progress);
        }
        switch (op.kind) {
        case 0:
            ID2D1GeometrySink_SetFillMode(sink, op.flag);
            break;
        case 1:
            ID2D1GeometrySink_SetSegmentFlags(sink, op.flag);
            break;
        case 2:
            ID2D1GeometrySink_BeginFigure(sink, op.point[0], op.flag);
            break;
        case 3:
            ID2D1GeometrySink_AddLine(sink, op.point[0]);
            break;
        case 4: {
            D2D1_BEZIER_SEGMENT curve = {op.point[0], op.point[1], op.point[2]};
            ID2D1GeometrySink_AddBezier(sink, &curve);
            break;
        }
        case 5:
            ID2D1GeometrySink_EndFigure(sink, op.flag);
            break;
        }
    }
    if (SUCCEEDED(ID2D1GeometrySink_Close(sink))) {
        goto done;
    }
failed:
    ID2D1PathGeometry_Release(path);
    path = NULL;
done:
    if (sink) {
        ID2D1GeometrySink_Release(sink);
    }
    free(left.ops);
    free(right.ops);
    return path;
}
static double path_slice(PathRecorder *rec, ID2D1GeometrySink *sink, double low, double high)
{
    D2D1_POINT_2F first = {0}, prev = {0};
    double distance = 0;
    BOOL drawing = FALSE;
    D2D1_FIGURE_BEGIN begin = D2D1_FIGURE_BEGIN_HOLLOW;
    for (size_t index = 0; index < rec->count; index++) {
        PathOp op = rec->ops[index];
        if (op.kind == 0) {
            if (sink) {
                ID2D1GeometrySink_SetFillMode(sink, op.flag);
            }
            continue;
        }
        if (op.kind == 1) {
            if (sink) {
                ID2D1GeometrySink_SetSegmentFlags(sink, op.flag);
            }
            continue;
        }
        if (op.kind == 2) {
            first = prev = op.point[0];
            begin = op.flag;
            continue;
        }
        if (op.kind == 3 || (op.kind == 5 && op.flag == D2D1_FIGURE_END_CLOSED)) {
            D2D1_POINT_2F next = op.kind == 3 ? op.point[0] : first;
            double length = hypot(next.x - prev.x, next.y - prev.y), end = distance + length;
            if (sink && length > 0 && end > low && distance < high) {
                if (!drawing) {
                    ID2D1GeometrySink_BeginFigure(
                            sink, path_lerp(prev, next, (float)fmax(0, (low - distance) / length)), begin);
                    drawing = TRUE;
                }
                ID2D1GeometrySink_AddLine(sink, path_lerp(prev, next, (float)fmin(1, (high - distance) / length)));
            }
            prev = next;
            distance = end;
        }
        if (op.kind == 5 && drawing) {
            ID2D1GeometrySink_EndFigure(sink, D2D1_FIGURE_END_OPEN);
            drawing = FALSE;
        }
    }
    return distance;
}
static ID2D1PathGeometry *path_trim(ID2D1Factory *factory, ID2D1Geometry *geometry, float start, float span)
{
    PathRecorder rec = {0};
    ID2D1PathGeometry *path = NULL;
    ID2D1GeometrySink *sink = NULL;
    if (SUCCEEDED(path_record(geometry, &rec, D2D1_GEOMETRY_SIMPLIFICATION_OPTION_LINES)) &&
        SUCCEEDED(ID2D1Factory_CreatePathGeometry(factory, &path))) {
        HRESULT hr = ID2D1PathGeometry_Open(path, &sink);
        if (SUCCEEDED(hr)) {
            double length = path_slice(&rec, NULL, 0, 0);
            start -= floorf(start);
            path_slice(&rec, sink, start * length, fmin(1, start + span) * length);
            if (start + span > 1) {
                PathRecorder tail = rec;
                while (tail.count && tail.ops->kind == 0) {
                    tail.ops++;
                    tail.count--;
                }
                path_slice(&tail, sink, 0, (start + span - 1) * length);
            }
            hr = ID2D1GeometrySink_Close(sink);
            ID2D1GeometrySink_Release(sink);
        }
        if (FAILED(hr)) {
            ID2D1PathGeometry_Release(path);
            path = NULL;
        }
    }
    free(rec.ops);
    return path;
}
