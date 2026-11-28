# FFAL — Fast Function Approximation Library

This folder holds part of FFAL, the Fast Function Approximation Library, from
Intelligent Embedded Systems, University of Kassel (2013). Authors: Dr. Thiemo
Gruber and Peter Rudolph.

FFAL fits polynomials to a time series in a sliding or growing window. It
updates the fit with each new sample in constant time.

## Use in Wave Rider

The files here are **unmodified** and are used **only as a test reference**.
`tests/PolyFitTests.cpp` checks that Wave Rider's own fit
(`source/dsp/PolyFit.*`) gives the same results as FFAL's
`OrthogonalPolynomialSlidingWindow`. Only the `Tests` target compiles these
files, with compiler warnings off. The plugin does not contain them.

`source/dsp/PolyFit.*` is a port of FFAL's recurrences, so it keeps FFAL's
licence (LGPL-3.0-only).

## Version and source

- Version: FFAL 1.1
- Download: https://www.uni-kassel.de/eecs/en/sections/intelligent-embedded-systems/downloads.html
- Zip SHA-256: `adb9c3ed30cdbbda275c648ca43567d7f3829f941478ab0be2be8bcfca6d735f`
- Earlier home: http://www.ies-research.de/Software

Included: `OrthogonalPolynomialSlidingWindow` and
`TrigonometricPolynomialSlidingWindow` (C++ class, C wrapper header and
wrapper implementation each). Not included: the rest of FFAL, such as
`GrowingWindow`.

## Licence

LGPL-3.0. See `COPYING.LESSER` in this folder. The LGPL builds on the GPLv3,
which is in `LICENSE` at the repository root.

## Papers

- E. Fuchs, "Schnelle Quadratmittelapproximation in gleitenden Zeitfenstern
  mit diskreten orthogonalen Polynomen", Ph.D. thesis, Universität Passau,
  1999. (`OrthogonalPolynomialSlidingWindow`)
- E. Fuchs, T. Hanning, O. Schwarz, "An Update Algorithm for Fourier
  Coefficients", EUSIPCO 2004, pp. 1509–1512.
  (`TrigonometricPolynomialSlidingWindow`)
- E. Fuchs, T. Gruber, J. Nitschke, B. Sick, "Online Segmentation of Time
  Series Based on Polynomial Least-Squares Approximations", IEEE TPAMI 32(12),
  pp. 2232–2245, 2010. (`GrowingWindow` in FFAL; not included here)
