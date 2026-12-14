"""Build the native engine:   python setup.py build_ext --inplace"""
import os, sys
from setuptools import setup, Extension

if sys.platform == 'win32':
    cargs = ['/O2', '/std:c++17', '/DNOMINMAX']
    largs = []
else:
    cargs = ['-O3', '-std=c++17', '-fno-strict-aliasing']
    largs = ['-pthread']
    import platform
    arch = os.environ.get('ARCHFLAGS', '')
    if ('-arch x86_64' in arch) or (not arch and platform.machine().lower() in ('x86_64', 'amd64')):
        cargs.append('-mpopcnt')

setup(name='chessfast', version='1.0', py_modules=['ChessEngine', 'ChessEngine_py'],
      ext_modules=[Extension('_chessfast', sources=['native/_chessfast.cpp'], include_dirs=['native'],
                             depends=['native/chess_core.hpp'], extra_compile_args=cargs,
                             extra_link_args=largs, language='c++')])
