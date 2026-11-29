#include <boost/python.hpp>
#include <new>

#include "Point.h"
#include "Rect.h"

namespace python = boost::python;

namespace
{
PointFloat parsePointFloat(PyObject* tuple)
{
    float x, y;
    if (!PyArg_ParseTuple(tuple, "ff", &x, &y))
        python::throw_error_already_set();

    return PointFloat(x, y);
}

UPoint parseUPoint(PyObject* tuple)
{
    uint16_t x, y;
    if (!PyArg_ParseTuple(tuple, "HH", &x, &y))
        python::throw_error_already_set();

    return UPoint(x, y);
}

SPoint parseSPoint(PyObject* tuple)
{
    int16_t x, y;
    if (!PyArg_ParseTuple(tuple, "hh", &x, &y))
        python::throw_error_already_set();

    return SPoint(x, y);
}

Rect parseRect(PyObject* tuple)
{
    int16_t x, y;
    uint16_t width, height;
    if (!PyArg_ParseTuple(tuple, "hhHH", &x, &y, &width, &height))
        python::throw_error_already_set();

    return Rect(x, y, width, height);
}

void* checkTuple(PyObject* object)
{
    return PyTuple_Check(object) ? object : nullptr;
}

template <typename T, T (*parse)(PyObject*)>
void constructTuple(PyObject* object, python::converter::rvalue_from_python_stage1_data* data)
{
    auto* storage = reinterpret_cast<python::converter::rvalue_from_python_storage<T>*>(data);
    void* value = storage->storage.bytes;
    new (value) T(parse(object));
    data->convertible = value;
}

template <typename T, T (*parse)(PyObject*)>
void registerTupleConverter()
{
    python::converter::registry::push_back(
        &checkTuple,
        &constructTuple<T, parse>,
        python::type_id<T>(),
        &python::converter::wrap_pytype<&PyTuple_Type>::get_pytype);
}
}

void InitPython()
{
    Py_InitializeEx(0);

    registerTupleConverter<SPoint, parseSPoint>();
    registerTupleConverter<UPoint, parseUPoint>();
    registerTupleConverter<PointFloat, parsePointFloat>();
    registerTupleConverter<Rect, parseRect>();
}
