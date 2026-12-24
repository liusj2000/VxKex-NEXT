These are pre-built DLLs from third party sources.
Most of the time, they are DLLs extracted from newer versions of Windows,
which may or may not have been modified to work with VxKex.

kexpdfium.dll is PDFium, branch chromium/8230, without V8 and XFA, renamed from
pdfium.dll. It comes from https://github.com/bblanchon/pdfium-binaries (archives
pdfium-win-x64.tgz and pdfium-win-x86.tgz). KxPdf.dll loads it. If it is updated,
the license files in "02-Prebuilt Data\KexDir" must be updated as well.

d12ms.dll is currently not used but is placed here for potential future needs.