//
// Tests for Windows.Data.Pdf (KxPdf.dll), its activation through KxCom.dll, and
// the WARP fallback of D3D11CreateDevice (KxDx.dll).
//
// usage: win7-pdf-test.exe <dll directory> [real PDF file]
//
// The PDF files are created by the test, so that the correct result is known.
// Start it with win7-missing-api-build.cmd. Interface methods are called by
// vtable slot, independently of the declarations in VxKex.
//

#define _WIN32_WINNT 0x0601
#define COBJMACROS
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <objbase.h>
#include <objidl.h>
#include <initguid.h>
#include <d3d11.h>
#include <d2d1.h>
#undef LODWORD
#undef HIDWORD
#include <wincodec.h>
#include <wincrypt.h>
#include <psapi.h>
#include <xpsobjectmodel.h>
#include <stdio.h>
#include <math.h>

static int g_Pass, g_Fail, g_Skip;

#define CHECK(x) do { \
    if (x) { ++g_Pass; printf("[PASS] %s\n", #x); } \
    else { DWORD e = GetLastError(); ++g_Fail; printf("[FAIL] line %d: %s (last error %lu)\n", __LINE__, #x, e); } \
} while (0)
#define SKIP(why) do { ++g_Skip; printf("[SKIP] %s\n", why); } while (0)

#define SLOT(o, n) ((*(void ***) (o))[n])
typedef HRESULT (STDMETHODCALLTYPE *PFN_0)(void *);
typedef HRESULT (STDMETHODCALLTYPE *PFN_P)(void *, const void *);
typedef HRESULT (STDMETHODCALLTYPE *PFN_U)(void *, ULONG);
typedef HRESULT (STDMETHODCALLTYPE *PFN_PP)(void *, const void *, const void *);
typedef HRESULT (STDMETHODCALLTYPE *PFN_UP)(void *, ULONG, void *);
typedef HRESULT (STDMETHODCALLTYPE *PFN_PPP)(void *, const void *, const void *, const void *);
#define CALL0(o, n) (((PFN_0) SLOT(o, n))(o))
#define CALLP(o, n, a) (((PFN_P) SLOT(o, n))(o, a))
#define CALLU(o, n, a) (((PFN_U) SLOT(o, n))(o, a))
#define CALLPP(o, n, a, b) (((PFN_PP) SLOT(o, n))(o, a, b))
#define CALLUP(o, n, a, b) (((PFN_UP) SLOT(o, n))(o, a, b))
#define CALLPPP(o, n, a, b, c) (((PFN_PPP) SLOT(o, n))(o, a, b, c))
#define QUERY(o, iid, out) CALLPP(o, 0, iid, out)
#define RELEASE(o) ((ULONG) CALL0(o, 2))

typedef struct { float X, Y, Width, Height; } RECTF;
typedef struct { float Width, Height; } SIZEF;
typedef struct { BYTE A, R, G, B; } COLOR;
typedef struct { D2D1_RECT_F Source; UINT32 Width, Height; D2D1_COLOR_F Background; BOOLEAN IgnoreHighContrast; } PARAMS;

enum { StaticsFromFile = 6, StaticsFromFilePassword, StaticsFromStream, StaticsFromStreamPassword };
enum { DocGetPage = 6, DocPageCount, DocIsProtected };
enum { PageRender = 6, PageRenderOptions, PagePrepare, PageIndex, PageSize, PageDimensions, PageRotation, PageZoom };
enum { OptGetSource = 6, OptPutSource, OptGetWidth, OptPutWidth, OptGetHeight, OptPutHeight, OptGetColor, OptPutColor,
    OptGetContrast, OptPutContrast, OptGetEncoder, OptPutEncoder };
enum { RenderSurface = 3, RenderContext };

static const GUID G_Inspectable = {0xAF86E2E0,0xB12D,0x4C6A,{0x9C,0x5A,0xD7,0xAA,0x65,0x10,0x1E,0x90}};
static const GUID G_ActivationFactory = {0x00000035,0,0,{0xC0,0,0,0,0,0,0,0x46}};
static const GUID G_AsyncInfo = {0x00000036,0,0,{0xC0,0,0,0,0,0,0,0x46}};
static const GUID G_AsyncAction = {0x5A648006,0x843A,0x4DA9,{0x86,0x5B,0x9D,0x26,0xE5,0xDF,0xAD,0x7B}};
static const GUID G_AsyncLoad = {0xD6B166EC,0x099A,0x5EE2,{0xAD,0x2E,0xF4,0xC8,0x86,0x14,0xAA,0xBB}};
static const GUID G_Closable = {0x30D5A829,0x7FA4,0x4026,{0x83,0xBB,0xD7,0x5B,0xAE,0x4E,0xA9,0x9E}};
static const GUID G_Ras = {0x905A0FE1,0xBC53,0x11DF,{0x8C,0x49,0,0x1E,0x4F,0xC6,0x86,0xDA}};
static const GUID G_Statics = {0x433A0B5F,0xC007,0x4788,{0x90,0xF2,0x08,0x14,0x3D,0x92,0x25,0x99}};
static const GUID G_Document = {0xAC7EBEDD,0x80FA,0x4089,{0x84,0x6E,0x81,0xB7,0x7F,0xF5,0xA8,0x6C}};
static const GUID G_Page = {0x9DB4B0C8,0x5320,0x4CFC,{0xAD,0x76,0x49,0x3F,0xDA,0xD0,0xE5,0x94}};
static const GUID G_Options = {0x3C98056F,0xB7CF,0x4C29,{0x9A,0x04,0x52,0xD9,0x02,0x67,0xF4,0x25}};
static const GUID G_Renderer = {0x7D9DCD91,0xD277,0x4947,{0x85,0x27,0x07,0xA0,0xDA,0xED,0xA9,0x4A}};
static const GUID G_StorageItem = {0x4207A996,0xCA2F,0x42F7,{0xBD,0xE8,0x8B,0x10,0x45,0x7A,0x7F,0x30}};
static const GUID G_Factory1 = {0xBB12D362,0xDAEE,0x4B9A,{0xAA,0x1D,0x14,0xBA,0x40,0x1C,0xFA,0x1F}};
static const GUID G_PackageFactoryClass = {0x348EF17D,0x6C81,0x4982,{0x92,0xB4,0xEE,0x18,0x8A,0x43,0x86,0x7A}};
static const GUID G_PackageFactory = {0xD2959BF7,0xB31B,0x4A3D,{0x96,0x00,0x71,0x2E,0xB1,0x33,0x5B,0xA4}};

typedef HRESULT (WINAPI *PFN_STREAM)(PCWSTR, DWORD, REFIID, void **);
typedef HRESULT (WINAPI *PFN_CREATESTRING)(PCWSTR, UINT32, void **);
typedef HRESULT (WINAPI *PFN_DELETESTRING)(void *);
typedef HRESULT (WINAPI *PFN_GETFACTORY)(void *, REFIID, void **);
typedef HRESULT (WINAPI *PFN_ACTIVATE)(void *, void **);
typedef HRESULT (WINAPI *PFN_CREATERENDERER)(IDXGIDevice *, void **);

static PFN_STREAM pStream;
static PFN_CREATESTRING pCreateString;
static PFN_DELETESTRING pDeleteString;
static PFN_GETFACTORY pGetFactory;
static PFN_ACTIVATE pActivate;
static PFN_CREATERENDERER pCreateRenderer;
static PFN_D3D11_CREATE_DEVICE pCreateDevice;
static PFN_D3D11_CREATE_DEVICE_AND_SWAP_CHAIN pCreateDeviceAndSwapChain;
static void *g_Statics;
static WCHAR g_Dir[MAX_PATH];

//
// PDF generator
//

typedef struct { char *Data; int Length; int Offsets[32]; int Objects; } PDF;

static void Put(PDF *p, const char *Format, ...)
{
    va_list Args;
    va_start(Args, Format);
    p->Length += vsprintf(p->Data + p->Length, Format, Args);
    va_end(Args);
}
static void BeginObject(PDF *p, int n)
{
    p->Offsets[n] = p->Length;
    if (n > p->Objects) p->Objects = n;
    Put(p, "%d 0 obj\n", n);
}
static void PutStream(PDF *p, int n, const char *Extra, const void *Data, int Length)
{
    BeginObject(p, n);
    Put(p, "<< %s /Length %d >>\nstream\n", Extra, Length);
    memcpy(p->Data + p->Length, Data, Length);
    p->Length += Length;
    Put(p, "\nendstream\nendobj\n");
}
static void StartPdf(PDF *p)
{
    ZeroMemory(p, sizeof(*p));
    p->Data = (char *) malloc(1 << 20);
    Put(p, "%%PDF-1.4\n");
}
static void EndPdf(PDF *p, const char *Trailer)
{
    int i, Start = p->Length;
    Put(p, "xref\n0 %d\n0000000000 65535 f \n", p->Objects + 1);
    for (i = 1; i <= p->Objects; ++i) Put(p, "%010d 00000 n \n", p->Offsets[i]);
    Put(p, "trailer\n<< /Size %d /Root 1 0 R %s >>\nstartxref\n%d\n%%%%EOF\n", p->Objects + 1, Trailer, Start);
}
static void TempFile(PCWSTR Name, WCHAR *Path) { wsprintfW(Path, L"%s%lu-%s", g_Dir, GetCurrentProcessId(), Name); }
static void SavePdf(PDF *p, WCHAR *Path)
{
    DWORD Written;
    HANDLE h = CreateFileW(Path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    WriteFile(h, p->Data, p->Length, &Written, NULL);
    CloseHandle(h);
    free(p->Data);
}

// Red in the top left, green in the bottom right corner. The rest is empty.
static const char Content[] =
    "1 0 0 rg 0 250 50 50 re f\n"
    "0 1 0 rg 150 0 50 50 re f\n";

//
// Four pages of 200 x 300 points:
//   0: plain   1: rotated by 90 degrees   2: cropped to the red square and
//   its surroundings   3: with a form field which is blue
//
static void CreateMainPdf(WCHAR *Path)
{
    PDF p;
    StartPdf(&p);
    BeginObject(&p, 1);
    Put(&p, "<< /Type /Catalog /Pages 2 0 R /AcroForm << /Fields [8 0 R] >> >>\nendobj\n");
    BeginObject(&p, 2);
    Put(&p, "<< /Type /Pages /Kids [3 0 R 4 0 R 5 0 R 6 0 R] /Count 4 /MediaBox [0 0 200 300] >>\nendobj\n");
    BeginObject(&p, 3);
    Put(&p, "<< /Type /Page /Parent 2 0 R /Contents 7 0 R /Resources << >> >>\nendobj\n");
    BeginObject(&p, 4);
    Put(&p, "<< /Type /Page /Parent 2 0 R /Contents 7 0 R /Resources << >> /Rotate 90 >>\nendobj\n");
    BeginObject(&p, 5);
    Put(&p, "<< /Type /Page /Parent 2 0 R /Contents 7 0 R /Resources << >> /MediaBox [0 0 200 300] /CropBox [0 200 100 300] /TrimBox [10 210 90 290] >>\nendobj\n");
    BeginObject(&p, 6);
    Put(&p, "<< /Type /Page /Parent 2 0 R /Contents 7 0 R /Resources << >> /Annots [8 0 R] >>\nendobj\n");
    PutStream(&p, 7, "", Content, sizeof(Content) - 1);
    BeginObject(&p, 8);
    Put(&p, "<< /Type /Annot /Subtype /Widget /FT /Tx /T (Field) /V (x) /F 4 /P 6 0 R /Rect [50 100 150 150] /AP << /N 9 0 R >> >>\nendobj\n");
    PutStream(&p, 9, "/Type /XObject /Subtype /Form /BBox [0 0 100 50] /Resources << >>", "0 0 1 rg 0 0 100 50 re f", 24);
    EndPdf(&p, "");
    SavePdf(&p, Path);
}

//
// Encryption with the standard security handler, revision 2 (40-bit RC4)
//

static void Rc4(const BYTE *Key, int KeyLength, BYTE *Data, int Length)
{
    BYTE s[256], t;
    int i, j, n;
    for (i = 0; i < 256; ++i) s[i] = (BYTE) i;
    for (i = j = 0; i < 256; ++i) { j = (j + s[i] + Key[i % KeyLength]) & 255; t = s[i]; s[i] = s[j]; s[j] = t; }
    for (i = j = n = 0; n < Length; ++n) {
        i = (i + 1) & 255; j = (j + s[i]) & 255; t = s[i]; s[i] = s[j]; s[j] = t;
        Data[n] ^= s[(s[i] + s[j]) & 255];
    }
}
static void Md5(const BYTE *Data, int Length, BYTE *Hash)
{
    HCRYPTPROV Provider;
    HCRYPTHASH h;
    DWORD Size = 16;
    CryptAcquireContextW(&Provider, NULL, NULL, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT);
    CryptCreateHash(Provider, CALG_MD5, 0, 0, &h);
    CryptHashData(h, Data, Length, 0);
    CryptGetHashParam(h, HP_HASHVAL, Hash, &Size, 0);
    CryptDestroyHash(h);
    CryptReleaseContext(Provider, 0);
}
static void PadPassword(const char *Password, BYTE *Out)
{
    static const BYTE Padding[32] = {
        0x28,0xBF,0x4E,0x5E,0x4E,0x75,0x8A,0x41,0x64,0x00,0x4E,0x56,0xFF,0xFA,0x01,0x08,
        0x2E,0x2E,0x00,0xB6,0xD0,0x68,0x3E,0x80,0x2F,0x0C,0xA9,0xFE,0x64,0x53,0x69,0x7A };
    int n = (int) strlen(Password);
    memcpy(Out, Password, n);
    memcpy(Out + n, Padding, 32 - n);
}
static void HexString(const BYTE *Data, int Length, char *Out)
{
    int i;
    *Out++ = '<';
    for (i = 0; i < Length; ++i) Out += sprintf(Out, "%02X", Data[i]);
    strcpy(Out, ">");
}
static void CreateEncryptedPdf(WCHAR *Path, const char *User, const char *Owner)
{
    static const BYTE Id[16] = {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16};
    BYTE Hash[16], Key[5], O[32], U[32], Mix[100], Stream[sizeof(Content)];
    char HexO[70], HexU[70], HexId[40], Trailer[400];
    LONG Permissions = -4;
    PDF p;

    PadPassword(Owner, Mix); Md5(Mix, 32, Hash);
    PadPassword(User, O); Rc4(Hash, 5, O, 32);
    PadPassword(User, Mix); memcpy(Mix + 32, O, 32); memcpy(Mix + 64, &Permissions, 4); memcpy(Mix + 68, Id, 16);
    Md5(Mix, 84, Hash); memcpy(Key, Hash, 5);
    PadPassword("", U); Rc4(Key, 5, U, 32);

    // The content is object 4, generation 0.
    memcpy(Mix, Key, 5); Mix[5] = 4; Mix[6] = Mix[7] = Mix[8] = Mix[9] = 0;
    Md5(Mix, 10, Hash);
    memcpy(Stream, Content, sizeof(Content));
    Rc4(Hash, 10, Stream, sizeof(Content) - 1);

    StartPdf(&p);
    BeginObject(&p, 1);
    Put(&p, "<< /Type /Catalog /Pages 2 0 R >>\nendobj\n");
    BeginObject(&p, 2);
    Put(&p, "<< /Type /Pages /Kids [3 0 R] /Count 1 >>\nendobj\n");
    BeginObject(&p, 3);
    Put(&p, "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 300] /Contents 4 0 R /Resources << >> >>\nendobj\n");
    PutStream(&p, 4, "", Stream, sizeof(Content) - 1);
    BeginObject(&p, 5);
    HexString(O, 32, HexO); HexString(U, 32, HexU); HexString(Id, 16, HexId);
    Put(&p, "<< /Filter /Standard /V 1 /R 2 /O %s /U %s /P %ld >>\nendobj\n", HexO, HexU, Permissions);
    sprintf(Trailer, "/Encrypt 5 0 R /ID [%s %s]", HexId, HexId);
    EndPdf(&p, Trailer);
    SavePdf(&p, Path);
}

//
// Helpers
//

static void *Str(PCWSTR s) { void *h = NULL; pCreateString(s, (UINT32) wcslen(s), &h); return h; }

typedef struct { void **Vtbl; LONG Ref; HANDLE Event; int Status; } HANDLER;
static HRESULT STDMETHODCALLTYPE HQuery(HANDLER *h, REFIID iid, void **o) { *o = h; InterlockedIncrement(&h->Ref); return S_OK; }
static ULONG STDMETHODCALLTYPE HAddRef(HANDLER *h) { return InterlockedIncrement(&h->Ref); }
static ULONG STDMETHODCALLTYPE HRelease(HANDLER *h) { return InterlockedDecrement(&h->Ref); }
static HRESULT STDMETHODCALLTYPE HInvoke(HANDLER *h, void *Sender, int Status) { h->Status = Status; SetEvent(h->Event); return S_OK; }
static void *HandlerVtbl[] = { HQuery, HAddRef, HRelease, HInvoke };

// Returns the final status of an IAsyncAction or IAsyncOperation.
static int Wait(void *Op)
{
    HANDLER h;
    int i;
    h.Vtbl = HandlerVtbl; h.Ref = 1; h.Status = -1; h.Event = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (SUCCEEDED(CALLP(Op, 6, &h))) {
        WaitForSingleObject(h.Event, 60000);
        for (i = 0; i < 300 && *(volatile LONG *) &h.Ref != 1; ++i) Sleep(10);
    }
    CloseHandle(h.Event);
    return h.Status;
}

static HRESULT LoadStream(void *Stream, PCWSTR Password, void **Document)
{
    void *Op = NULL, *p;
    HRESULT hr;
    *Document = NULL;
    if (Password) {
        p = Str(Password);
        hr = CALLPPP(g_Statics, StaticsFromStreamPassword, Stream, p, &Op);
        pDeleteString(p);
    } else {
        hr = CALLPP(g_Statics, StaticsFromStream, Stream, &Op);
    }
    if (FAILED(hr)) return hr;
    Wait(Op);
    hr = CALLP(Op, 8, Document);
    RELEASE(Op);
    return hr;
}
static HRESULT Load(PCWSTR Path, PCWSTR Password, void **Document)
{
    void *Stream;
    HRESULT hr = pStream(Path, 0, &G_Ras, &Stream);
    *Document = NULL;
    if (FAILED(hr)) return hr;
    hr = LoadStream(Stream, Password, Document);
    RELEASE(Stream);
    return hr;
}

static BOOL Close(void *Object)
{
    void *c;
    HRESULT hr;
    if (FAILED(QUERY(Object, &G_Closable, &c))) return FALSE;
    hr = CALL0(c, 6);
    RELEASE(c);
    return SUCCEEDED(hr);
}

typedef struct { UINT Width, Height; DWORD *Pixels; GUID Container; } IMAGE;

// Render to a file with RenderToStreamAsync and decode the file with WIC.
static HRESULT RenderFile(void *Page, void *Options, IMAGE *Image)
{
    static IWICImagingFactory *Wic;
    IWICBitmapDecoder *Decoder;
    IWICBitmapFrameDecode *Frame;
    IWICBitmapSource *Converted;
    WCHAR Path[MAX_PATH];
    void *Stream = NULL, *Op = NULL;
    HRESULT hr;
    HANDLE h;
    DWORD Written, i;
    char Junk[1000];

    ZeroMemory(Image, sizeof(*Image));
    TempFile(L"render.tmp", Path);
    // The file has contents which must be replaced completely.
    memset(Junk, 'x', sizeof(Junk));
    h = CreateFileW(Path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    for (i = 0; i < 500; ++i) WriteFile(h, Junk, sizeof(Junk), &Written, NULL);
    CloseHandle(h);

    hr = pStream(Path, 1, &G_Ras, &Stream);
    if (FAILED(hr)) return hr;
    hr = Options ? CALLPPP(Page, PageRenderOptions, Stream, Options, &Op) : CALLPP(Page, PageRender, Stream, &Op);
    if (SUCCEEDED(hr)) { Wait(Op); hr = CALL0(Op, 8); RELEASE(Op); }
    RELEASE(Stream);
    if (SUCCEEDED(hr)) {
        if (!Wic) CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory, (void **) &Wic);
        hr = IWICImagingFactory_CreateDecoderFromFilename(Wic, Path, NULL, GENERIC_READ, WICDecodeMetadataCacheOnLoad, &Decoder);
        if (SUCCEEDED(hr)) {
            IWICBitmapDecoder_GetContainerFormat(Decoder, &Image->Container);
            IWICBitmapDecoder_GetFrame(Decoder, 0, &Frame);
            WICConvertBitmapSource(&GUID_WICPixelFormat32bppBGRA, (IWICBitmapSource *) Frame, &Converted);
            IWICBitmapSource_GetSize(Converted, &Image->Width, &Image->Height);
            Image->Pixels = (DWORD *) malloc(Image->Width * Image->Height * 4);
            hr = IWICBitmapSource_CopyPixels(Converted, NULL, Image->Width * 4, Image->Width * Image->Height * 4, (BYTE *) Image->Pixels);
            IWICBitmapSource_Release(Converted);
            IWICBitmapFrameDecode_Release(Frame);
            IWICBitmapDecoder_Release(Decoder);
        }
    }
    DeleteFileW(Path);
    return hr;
}
static DWORD Pixel(const IMAGE *i, UINT x, UINT y) { return (x < i->Width && y < i->Height) ? i->Pixels[y * i->Width + x] : 0x12345678; }
static BOOL Near(double a, double b) { return fabs(a - b) < 0.02; }

#define RED 0xFFFF0000
#define GREEN 0xFF00FF00
#define BLUE 0xFF0000FF
#define WHITE 0xFFFFFFFF

//
// Tests
//

static void TestActivation(HMODULE KxCom)
{
    void *Name, *Factory, *Factory2, *o;
    printf("\n== activation\n");
    Name = Str(L"Windows.Data.Pdf.PdfDocument");
    CHECK(pGetFactory(Name, &G_ActivationFactory, &Factory) == S_OK);
    CHECK(pGetFactory(Name, &G_Statics, &g_Statics) == S_OK && g_Statics);
    CHECK(QUERY(g_Statics, &G_ActivationFactory, &Factory2) == S_OK && Factory == Factory2);
    CHECK(pActivate(Name, &o) == E_NOTIMPL && !o);
    CHECK(pGetFactory(Name, &G_Page, &o) == E_NOINTERFACE && !o);
    RELEASE(Factory); RELEASE(Factory2);
    pDeleteString(Name);

    Name = Str(L"Windows.Data.Pdf.PdfPage");
    CHECK(pGetFactory(Name, &G_ActivationFactory, &o) == CLASS_E_CLASSNOTAVAILABLE);
    pDeleteString(Name);

    // Other classes still get the general factory of KxCom.
    Name = Str(L"Windows.UI.ViewManagement.UISettings");
    CHECK(pGetFactory(Name, &G_ActivationFactory, &o) == S_OK && o);
    CHECK(pActivate(Name, &Factory) == S_OK && Factory == o);
    pDeleteString(Name);
}

static void TestOptions(void)
{
    typedef HRESULT (STDMETHODCALLTYPE *PFN_RECT)(void *, RECTF);
    typedef HRESULT (STDMETHODCALLTYPE *PFN_COLOR)(void *, COLOR);
    typedef HRESULT (STDMETHODCALLTYPE *PFN_GUID)(void *, GUID);
    typedef HRESULT (STDMETHODCALLTYPE *PFN_BOOL)(void *, BOOLEAN);
    void *Name, *i, *o, *o2;
    RECTF r = {1, 2, 3, 4}, r2;
    COLOR c = {10, 20, 30, 40}, c2;
    GUID g;
    BOOLEAN b = 5;
    ULONG n = 5;

    printf("\n== PdfPageRenderOptions\n");
    Name = Str(L"Windows.Data.Pdf.PdfPageRenderOptions");
    CHECK(pActivate(Name, &i) == S_OK && QUERY(i, &G_Options, &o) == S_OK);
    RELEASE(i);
    CHECK(pActivate(Name, &o2) == S_OK && o2 != o);
    RELEASE(o2);
    pDeleteString(Name);
    CHECK(CALLP(o, OptGetSource, &r2) == S_OK && r2.X == 0 && r2.Height == 0);
    CHECK(CALLP(o, OptGetWidth, &n) == S_OK && n == 0);
    CHECK(CALLP(o, OptGetColor, &c2) == S_OK && c2.A == 255 && c2.R == 255 && c2.G == 255 && c2.B == 255);
    CHECK(CALLP(o, OptGetContrast, &b) == S_OK && b == 0);
    CHECK(CALLP(o, OptGetEncoder, &g) == S_OK && IsEqualGUID(&g, &CLSID_WICPngEncoder));
    ((PFN_RECT) SLOT(o, OptPutSource))(o, r);
    ((PFN_COLOR) SLOT(o, OptPutColor))(o, c);
    ((PFN_GUID) SLOT(o, OptPutEncoder))(o, CLSID_WICJpegEncoder);
    ((PFN_BOOL) SLOT(o, OptPutContrast))(o, 1);
    CALLU(o, OptPutWidth, 7);
    CALLU(o, OptPutHeight, 8);
    CHECK(CALLP(o, OptGetSource, &r2) == S_OK && !memcmp(&r, &r2, sizeof(r)));
    CHECK(CALLP(o, OptGetColor, &c2) == S_OK && !memcmp(&c, &c2, sizeof(c)));
    CHECK(CALLP(o, OptGetEncoder, &g) == S_OK && IsEqualGUID(&g, &CLSID_WICJpegEncoder));
    CHECK(CALLP(o, OptGetContrast, &b) == S_OK && b == 1);
    CHECK(CALLP(o, OptGetWidth, &n) == S_OK && n == 7 && CALLP(o, OptGetHeight, &n) == S_OK && n == 8);
    CHECK(RELEASE(o) == 0);
}

static void *NewOptions(RECTF *Source, ULONG Width, ULONG Height, COLOR *Color, const GUID *Encoder)
{
    typedef HRESULT (STDMETHODCALLTYPE *PFN_RECT)(void *, RECTF);
    typedef HRESULT (STDMETHODCALLTYPE *PFN_COLOR)(void *, COLOR);
    typedef HRESULT (STDMETHODCALLTYPE *PFN_GUID)(void *, GUID);
    void *Name = Str(L"Windows.Data.Pdf.PdfPageRenderOptions"), *i, *o;
    pActivate(Name, &i);
    pDeleteString(Name);
    QUERY(i, &G_Options, &o);
    RELEASE(i);
    if (Source) ((PFN_RECT) SLOT(o, OptPutSource))(o, *Source);
    if (Color) ((PFN_COLOR) SLOT(o, OptPutColor))(o, *Color);
    if (Encoder) ((PFN_GUID) SLOT(o, OptPutEncoder))(o, *Encoder);
    CALLU(o, OptPutWidth, Width);
    CALLU(o, OptPutHeight, Height);
    return o;
}

static HRESULT RenderWith(void *Page, RECTF *Source, ULONG Width, ULONG Height, COLOR *Color, const GUID *Encoder, IMAGE *Image)
{
    void *o = NewOptions(Source, Width, Height, Color, Encoder);
    HRESULT hr = RenderFile(Page, o, Image);
    RELEASE(o);
    return hr;
}

static void TestDocument(PCWSTR Path)
{
    void *Doc, *Page, *Page2, *Dim, *Op, *Stream, *o;
    SIZEF s;
    RECTF Media, Crop, Trim, Art, Source;
    COLOR Clear = {0, 0, 0, 0}, Yellow = {255, 255, 255, 0};
    IMAGE im;
    BOOLEAN b = 1;
    ULONG n;
    float z = 0;
    HANDLE h;

    printf("\n== PdfDocument and PdfPage\n");
    Op = (void *) 1;
    CHECK(CALLPP(g_Statics, StaticsFromStream, NULL, &Op) == E_INVALIDARG && !Op);
    CHECK(pStream(Path, 0, &G_Ras, &Stream) == S_OK);
    CHECK(CALLPP(g_Statics, StaticsFromStream, Stream, &Op) == S_OK && QUERY(Op, &G_AsyncLoad, &o) == S_OK && o == Op);
    RELEASE(o);
    CHECK(Wait(Op) == 1 && CALLP(Op, 8, &Doc) == S_OK && Doc);
    RELEASE(Op);
    // The document must not depend on the stream of the caller.
    CHECK(Close(Stream));
    RELEASE(Stream);

    CHECK(QUERY(Doc, &G_Document, &o) == S_OK && o == Doc && RELEASE(o) > 0);
    CHECK(CALLP(Doc, DocPageCount, &n) == S_OK && n == 4);
    CHECK(CALLP(Doc, DocIsProtected, &b) == S_OK && b == 0);
    CHECK(CALLUP(Doc, DocGetPage, 4, &Page) == (HRESULT) 0x8000000B && !Page);

    // Page 0
    CHECK(CALLUP(Doc, DocGetPage, 0, &Page) == S_OK && Page);
    CHECK(QUERY(Page, &G_Page, &o) == S_OK && o == Page && RELEASE(o) > 0);
    CHECK(CALLP(Page, PageSize, &s) == S_OK && Near(s.Width, 200 * 96 / 72.0) && Near(s.Height, 400));
    CHECK(CALLP(Page, PageIndex, &n) == S_OK && n == 0);
    CHECK(CALLP(Page, PageRotation, &n) == S_OK && n == 0);
    CHECK(CALLP(Page, PageZoom, &z) == S_OK && z == 1.0f);
    CHECK(CALLP(Page, PagePrepare, &Op) == S_OK && QUERY(Op, &G_AsyncAction, &o) == S_OK && RELEASE(o) > 0);
    CHECK(Wait(Op) == 1 && CALL0(Op, 8) == S_OK);
    RELEASE(Op);
    CHECK(RenderFile(Page, NULL, &im) == S_OK && im.Width == 267 && im.Height == 400 && IsEqualGUID(&im.Container, &GUID_ContainerFormatPng));
    CHECK(Pixel(&im, 10, 10) == RED && Pixel(&im, 60, 60) == RED && Pixel(&im, 72, 10) == WHITE && Pixel(&im, 10, 72) == WHITE);
    CHECK(Pixel(&im, 260, 390) == GREEN && Pixel(&im, 260, 10) == WHITE && Pixel(&im, 10, 390) == WHITE);
    free(im.Pixels);

    // Destination size: one value only, both, and a source rectangle
    CHECK(RenderWith(Page, NULL, 534, 0, NULL, NULL, &im) == S_OK && im.Width == 534 && im.Height == 801);
    CHECK(Pixel(&im, 125, 125) == RED && Pixel(&im, 140, 10) == WHITE);
    free(im.Pixels);
    CHECK(RenderWith(Page, NULL, 0, 200, NULL, NULL, &im) == S_OK && im.Width == 134 && im.Height == 200);
    free(im.Pixels);
    CHECK(RenderWith(Page, NULL, 100, 100, NULL, NULL, &im) == S_OK && im.Width == 100 && im.Height == 100);
    CHECK(Pixel(&im, 20, 12) == RED && Pixel(&im, 20, 20) == WHITE && Pixel(&im, 80, 90) == GREEN);
    free(im.Pixels);
    Source.X = 200; Source.Y = 333.333f; Source.Width = 66.6667f; Source.Height = 66.6667f;
    CHECK(RenderWith(Page, &Source, 200, 200, NULL, NULL, &im) == S_OK && im.Width == 200 && im.Height == 200);
    CHECK(Pixel(&im, 3, 3) == GREEN && Pixel(&im, 196, 196) == GREEN);
    free(im.Pixels);
    Source.X = 33.3333f; Source.Y = 33.3333f;
    CHECK(RenderWith(Page, &Source, 0, 0, NULL, NULL, &im) == S_OK && im.Width == 67 && im.Height == 67);
    CHECK(Pixel(&im, 20, 20) == RED && Pixel(&im, 50, 20) == WHITE && Pixel(&im, 20, 50) == WHITE);
    free(im.Pixels);
    Source.Width = -5;
    CHECK(RenderWith(Page, &Source, 0, 0, NULL, NULL, &im) == E_INVALIDARG);

    // Background
    CHECK(RenderWith(Page, NULL, 0, 0, &Clear, NULL, &im) == S_OK && Pixel(&im, 10, 10) == RED && Pixel(&im, 100, 100) >> 24 == 0);
    free(im.Pixels);
    CHECK(RenderWith(Page, NULL, 0, 0, &Yellow, NULL, &im) == S_OK && Pixel(&im, 10, 10) == RED && Pixel(&im, 100, 100) == 0xFFFFFF00);
    free(im.Pixels);

    // Encoders
    CHECK(RenderWith(Page, NULL, 0, 0, NULL, &CLSID_WICBmpEncoder, &im) == S_OK && IsEqualGUID(&im.Container, &GUID_ContainerFormatBmp) && Pixel(&im, 10, 10) == RED);
    free(im.Pixels);
    CHECK(RenderWith(Page, NULL, 0, 0, NULL, &CLSID_WICGifEncoder, &im) == S_OK && IsEqualGUID(&im.Container, &GUID_ContainerFormatGif) && Pixel(&im, 10, 10) == RED && Pixel(&im, 260, 390) == GREEN);
    free(im.Pixels);
    CHECK(RenderWith(Page, NULL, 0, 0, NULL, &CLSID_WICJpegEncoder, &im) == S_OK && IsEqualGUID(&im.Container, &GUID_ContainerFormatJpeg) && (Pixel(&im, 10, 10) & 0xF0F0F0) == 0xF00000);
    free(im.Pixels);
    CHECK(FAILED(RenderWith(Page, NULL, 0, 0, NULL, &G_Page, &im)));

    // Read only output
    CHECK(pStream(Path, 0, &G_Ras, &Stream) == S_OK);
    CHECK(CALLPP(Page, PageRender, Stream, &Op) == E_ACCESSDENIED && !Op);
    RELEASE(Stream);
    CHECK(CALLPP(Page, PageRender, NULL, &Op) == E_INVALIDARG);

    // Page 1 is rotated clockwise: the red square is now in the top right corner.
    CHECK(CALLUP(Doc, DocGetPage, 1, &Page2) == S_OK && CALLP(Page2, PageRotation, &n) == S_OK && n == 1);
    CHECK(CALLP(Page2, PageSize, &s) == S_OK && Near(s.Width, 400) && Near(s.Height, 200 * 96 / 72.0));
    CHECK(RenderFile(Page2, NULL, &im) == S_OK && im.Width == 400 && im.Height == 267);
    CHECK(Pixel(&im, 390, 10) == RED && Pixel(&im, 10, 10) == WHITE && Pixel(&im, 10, 260) == GREEN);
    free(im.Pixels);
    RELEASE(Page2);

    // Page 2 is cropped.
    CHECK(CALLUP(Doc, DocGetPage, 2, &Page2) == S_OK && CALLP(Page2, PageSize, &s) == S_OK && Near(s.Width, 400 / 3.0) && Near(s.Height, 400 / 3.0));
    CHECK(RenderFile(Page2, NULL, &im) == S_OK && Pixel(&im, 10, 10) == RED && Pixel(&im, 60, 60) == RED && Pixel(&im, 80, 80) == WHITE);
    free(im.Pixels);
    CHECK(CALLP(Page2, PageDimensions, &Dim) == S_OK);
    CALLP(Dim, 6, &Media); CALLP(Dim, 7, &Crop); CALLP(Dim, 9, &Trim); CALLP(Dim, 10, &Art);
    CHECK(Near(Media.X, 0) && Near(Media.Y, 0) && Near(Media.Width, 266.667) && Near(Media.Height, 400));
    CHECK(Near(Crop.X, 0) && Near(Crop.Y, 0) && Near(Crop.Width, 133.333) && Near(Crop.Height, 133.333));
    CHECK(Near(Trim.X, 13.333) && Near(Trim.Y, 13.333) && Near(Trim.Width, 106.667) && Near(Trim.Height, 106.667));
    CHECK(!memcmp(&Art, &Crop, sizeof(Art)));
    CHECK(RELEASE(Dim) == 0);
    RELEASE(Page2);

    // The boxes of page 0 are inherited from the parent.
    CHECK(CALLP(Page, PageDimensions, &Dim) == S_OK && CALLP(Dim, 6, &Media) == S_OK && Near(Media.Width, 266.667) && Near(Media.Height, 400));
    RELEASE(Dim);

    // Page 3 has a form field.
    CHECK(CALLUP(Doc, DocGetPage, 3, &Page2) == S_OK);
    CHECK(RenderFile(Page2, NULL, &im) == S_OK && Pixel(&im, 133, 233) == BLUE && Pixel(&im, 133, 180) == WHITE && Pixel(&im, 10, 10) == RED);
    free(im.Pixels);
    RELEASE(Page2);

    // Closing the document doesn't affect pages which are still in use.
    CHECK(Close(Doc) && CALLP(Doc, DocPageCount, &n) == (HRESULT) 0x80000013 && CALLUP(Doc, DocGetPage, 0, &Page2) == (HRESULT) 0x80000013);
    CHECK(RELEASE(Doc) == 0);
    CHECK(RenderFile(Page, NULL, &im) == S_OK && Pixel(&im, 10, 10) == RED);
    free(im.Pixels);
    h = CreateFileW(Path, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(h == INVALID_HANDLE_VALUE);
    CHECK(Close(Page) && CALLP(Page, PageSize, &s) == (HRESULT) 0x80000013 && RenderFile(Page, NULL, &im) == (HRESULT) 0x80000013);
    h = CreateFileW(Path, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(h != INVALID_HANDLE_VALUE);
    CloseHandle(h);
    CHECK(RELEASE(Page) == 0);
}

// A file object as supplied by a program. Only the path is available.
static void *g_ItemPath;
static HRESULT STDMETHODCALLTYPE ItemQuery(void *This, REFIID iid, void **o)
{
    *o = NULL;
    if (!IsEqualIID(iid, &IID_IUnknown) && !IsEqualIID(iid, &G_StorageItem)) return E_NOINTERFACE;
    *o = This;
    return S_OK;
}
static ULONG STDMETHODCALLTYPE ItemRef(void *This) { return 1; }
static HRESULT STDMETHODCALLTYPE ItemPath(void *This, void **o) { *o = g_ItemPath; g_ItemPath = NULL; return S_OK; }
static void *ItemVtbl[] = { ItemQuery, ItemRef, ItemRef, 0, 0, 0, 0, 0, 0, 0, 0, 0, ItemPath };

static void TestFiles(PCWSTR Path)
{
    static const char *Bad[] = { "", "this is not a PDF file", "%PDF-1.4\n1 0 obj\n<< /Type /Catalog" };
    WCHAR Temp[MAX_PATH];
    void *Doc, *Page, *Op, **Item = ItemVtbl;
    IMAGE im;
    BOOLEAN b;
    ULONG n;
    DWORD Written;
    HANDLE h;
    int i;

    printf("\n== passwords and damaged files\n");
    TempFile(L"locked.pdf", Temp);
    CreateEncryptedPdf(Temp, "secret", "owner");
    CHECK(Load(Temp, NULL, &Doc) == (HRESULT) 0x8007052B && !Doc);
    CHECK(Load(Temp, L"wrong", &Doc) == (HRESULT) 0x8007052B && !Doc);
    CHECK(Load(Temp, L"secret", &Doc) == S_OK && Doc);
    CHECK(CALLP(Doc, DocIsProtected, &b) == S_OK && b == 1);
    CHECK(CALLUP(Doc, DocGetPage, 0, &Page) == S_OK && RenderFile(Page, NULL, &im) == S_OK);
    CHECK(Pixel(&im, 10, 10) == RED && Pixel(&im, 260, 390) == GREEN);
    free(im.Pixels);
    RELEASE(Page); RELEASE(Doc);
    CHECK(Load(Temp, L"owner", &Doc) == S_OK && Doc);
    RELEASE(Doc);
    CreateEncryptedPdf(Temp, "", "owner");
    CHECK(Load(Temp, NULL, &Doc) == S_OK && CALLP(Doc, DocIsProtected, &b) == S_OK && b == 0);
    RELEASE(Doc);
    CHECK(DeleteFileW(Temp));

    for (i = 0; i < 3; ++i) {
        h = CreateFileW(Temp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
        WriteFile(h, Bad[i], (DWORD) strlen(Bad[i]), &Written, NULL);
        CloseHandle(h);
        CHECK(Load(Temp, NULL, &Doc) == E_FAIL && !Doc);
    }
    h = CreateFileW(Temp, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(h != INVALID_HANDLE_VALUE);
    CloseHandle(h);
    // Larger than PDFium can handle
    h = CreateFileW(Temp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (DeviceIoControl(h, 0x900C4 /* FSCTL_SET_SPARSE */, NULL, 0, NULL, 0, &Written, NULL)) {
        LARGE_INTEGER o;
        o.QuadPart = 0x100000000;
        SetFilePointerEx(h, o, NULL, FILE_BEGIN);
        SetEndOfFile(h);
        CloseHandle(h);
        CHECK(Load(Temp, NULL, &Doc) == HRESULT_FROM_WIN32(ERROR_FILE_TOO_LARGE) && !Doc);
    } else {
        CloseHandle(h);
        SKIP("sparse files are not supported");
    }
    DeleteFileW(Temp);

    printf("\n== LoadFromFileAsync\n");
    g_ItemPath = Str(Path);
    CHECK(CALLPP(g_Statics, StaticsFromFile, &Item, &Op) == S_OK && Wait(Op) == 1 && CALLP(Op, 8, &Doc) == S_OK);
    CHECK(CALLP(Doc, DocPageCount, &n) == S_OK && n == 4);
    RELEASE(Op); RELEASE(Doc);
    g_ItemPath = NULL;
    CHECK(CALLPP(g_Statics, StaticsFromFile, &Item, &Op) == E_NOTIMPL && !Op);
    g_ItemPath = Str(L"C:\\no such file.pdf");
    CHECK(CALLPP(g_Statics, StaticsFromFile, &Item, &Op) == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND));
}

static SIZE_T PrivateBytes(void)
{
    PROCESS_MEMORY_COUNTERS_EX c;
    c.cb = sizeof(c);
    GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *) &c, sizeof(c));
    return c.PrivateUsage;
}

static void OpenRenderClose(PCWSTR Path)
{
    void *Doc, *Page;
    IMAGE im;
    if (FAILED(Load(Path, NULL, &Doc))) return;
    if (SUCCEEDED(CALLUP(Doc, DocGetPage, 3, &Page))) {
        if (SUCCEEDED(RenderFile(Page, NULL, &im))) free(im.Pixels);
        RELEASE(Page);
    }
    RELEASE(Doc);
}

typedef struct { void *Doc; int Errors; } WORKER;
static DWORD WINAPI DocumentThread(void *Parameter)
{
    WORKER *w = (WORKER *) Parameter;
    void *Page;
    SIZEF s;
    ULONG i;
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    for (i = 0; i < 200; ++i) {
        if (FAILED(CALLUP(w->Doc, DocGetPage, i % 4, &Page))) { ++w->Errors; continue; }
        if (FAILED(CALLP(Page, PageSize, &s)) || !Near(s.Width, i % 4 == 1 ? 400 : i % 4 == 2 ? 133.333 : 266.667)) ++w->Errors;
        RELEASE(Page);
    }
    CoUninitialize();
    return 0;
}

static void TestLeaksAndThreads(PCWSTR Path)
{
    WORKER w[4];
    HANDLE t[4];
    SIZE_T Before, After;
    DWORD Handles, HandlesAfter;
    void *Doc;
    int i, Errors;

    printf("\n== leaks and threads\n");
    for (i = 0; i < 30; ++i) OpenRenderClose(Path);
    Before = PrivateBytes();
    GetProcessHandleCount(GetCurrentProcess(), &Handles);
    for (i = 0; i < 100; ++i) OpenRenderClose(Path);
    After = PrivateBytes();
    GetProcessHandleCount(GetCurrentProcess(), &HandlesAfter);
    printf("private bytes %lu -> %lu KB, handles %lu -> %lu\n", (DWORD) (Before / 1024), (DWORD) (After / 1024), Handles, HandlesAfter);
    CHECK(After < Before + 3 * 1024 * 1024);
    CHECK(HandlesAfter < Handles + 20);

    CHECK(Load(Path, NULL, &Doc) == S_OK);
    for (i = 0; i < 4; ++i) { w[i].Doc = Doc; w[i].Errors = 0; t[i] = CreateThread(NULL, 0, DocumentThread, &w[i], 0, NULL); }
    CHECK(WaitForMultipleObjects(4, t, TRUE, 60000) == WAIT_OBJECT_0);
    for (i = Errors = 0; i < 4; ++i) { Errors += w[i].Errors; CloseHandle(t[i]); }
    CHECK(Errors == 0);
    CHECK(RELEASE(Doc) == 0);
}

static ID3D11Device *TestWarp(void)
{
    ID3D11Device *Hardware = NULL, *Device = NULL;
    IDXGISwapChain *Chain = NULL;
    DXGI_SWAP_CHAIN_DESC Desc = {0};
    D3D_FEATURE_LEVEL Level = (D3D_FEATURE_LEVEL) 0;
    HRESULT hr;
    HWND Window;

    printf("\n== D3D11CreateDevice\n");
    SetEnvironmentVariableW(L"VXKEX_D3D11_WARP_FALLBACK", NULL);
    hr = pCreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &Hardware, NULL, NULL);
    printf("hardware device: %08lX\n", hr);
    if (hr == DXGI_ERROR_UNSUPPORTED) {
        CHECK(!Hardware);
        SetEnvironmentVariableW(L"VXKEX_D3D11_WARP_FALLBACK", L"0");
        CHECK(pCreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, NULL, 0, D3D11_SDK_VERSION, &Hardware, NULL, NULL) == DXGI_ERROR_UNSUPPORTED);
        SetEnvironmentVariableW(L"VXKEX_D3D11_WARP_FALLBACK", L"1");
        CHECK(pCreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &Device, &Level, NULL) == S_OK && Device);
        CHECK(Level >= D3D_FEATURE_LEVEL_10_0);
        // Other failures are not hidden.
        CHECK(pCreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, NULL, 0, 1, &Hardware, NULL, NULL) == E_INVALIDARG && !Hardware);
        CHECK(FAILED(pCreateDevice(NULL, D3D_DRIVER_TYPE_SOFTWARE, NULL, 0, NULL, 0, D3D11_SDK_VERSION, &Hardware, NULL, NULL)) && !Hardware);
        Window = CreateWindowExW(0, L"STATIC", L"", WS_OVERLAPPEDWINDOW, 0, 0, 100, 100, NULL, NULL, NULL, NULL);
        Desc.BufferCount = 1;
        Desc.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        Desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        Desc.OutputWindow = Window;
        Desc.SampleDesc.Count = 1;
        Desc.Windowed = TRUE;
        CHECK(pCreateDeviceAndSwapChain(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, NULL, 0, D3D11_SDK_VERSION, &Desc, &Chain, &Hardware, NULL, NULL) == S_OK && Chain && Hardware);
        if (Chain) IDXGISwapChain_Release(Chain);
        if (Hardware) ID3D11Device_Release(Hardware);
        DestroyWindow(Window);
    } else {
        SKIP("this computer has a hardware device, so the fallback can't be tested");
        Device = Hardware;
    }
    return Device;
}

// Read the pixels of a texture.
static void ReadTexture(ID3D11Device *Device, ID3D11Texture2D *Texture, IMAGE *Image)
{
    D3D11_TEXTURE2D_DESC d;
    D3D11_MAPPED_SUBRESOURCE m;
    ID3D11DeviceContext *Context;
    ID3D11Texture2D *Copy;
    UINT y;
    ID3D11Texture2D_GetDesc(Texture, &d);
    d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; d.MiscFlags = 0;
    ID3D11Device_CreateTexture2D(Device, &d, NULL, &Copy);
    ID3D11Device_GetImmediateContext(Device, &Context);
    ID3D11DeviceContext_CopyResource(Context, (ID3D11Resource *) Copy, (ID3D11Resource *) Texture);
    ID3D11DeviceContext_Map(Context, (ID3D11Resource *) Copy, 0, D3D11_MAP_READ, 0, &m);
    Image->Width = d.Width; Image->Height = d.Height;
    Image->Pixels = (DWORD *) malloc(d.Width * d.Height * 4);
    for (y = 0; y < d.Height; ++y) memcpy(Image->Pixels + y * d.Width, (BYTE *) m.pData + y * m.RowPitch, d.Width * 4);
    ID3D11DeviceContext_Unmap(Context, (ID3D11Resource *) Copy, 0);
    ID3D11DeviceContext_Release(Context);
    ID3D11Texture2D_Release(Copy);
}
static ID3D11Texture2D *NewTexture(ID3D11Device *Device, UINT Width, UINT Height, DWORD Color)
{
    D3D11_TEXTURE2D_DESC d = {0};
    D3D11_SUBRESOURCE_DATA s = {0};
    ID3D11Texture2D *t = NULL;
    DWORD *p = (DWORD *) malloc(Width * Height * 4);
    UINT i;
    for (i = 0; i < Width * Height; ++i) p[i] = Color;
    d.Width = Width; d.Height = Height; d.MipLevels = d.ArraySize = d.SampleDesc.Count = 1;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.BindFlags = D3D11_BIND_RENDER_TARGET;
    s.pSysMem = p; s.SysMemPitch = Width * 4;
    ID3D11Device_CreateTexture2D(Device, &d, &s, &t);
    free(p);
    return t;
}

// ID2D1DeviceContext slots
enum { DcSetTransform = 30, DcBeginDraw = 48, DcEndDraw = 49, DcSetDpi = 51, DcBitmapFromSurface = 62, DcCommandList = 67, DcSetTarget = 74 };
typedef void (STDMETHODCALLTYPE *PFN_VP)(void *, const void *);
typedef void (STDMETHODCALLTYPE *PFN_V0)(void *);
typedef void (STDMETHODCALLTYPE *PFN_VFF)(void *, float, float);

static void SetScale(void *Dc, float x, float y, float dx, float dy)
{
    D2D1_MATRIX_3X2_F m;
    m._11 = x; m._12 = 0; m._21 = 0; m._22 = y; m._31 = dx; m._32 = dy;
    ((PFN_VP) SLOT(Dc, DcSetTransform))(Dc, &m);
}

// Two pages with the correct size and order, each with an image at 300 DPI.
static BOOL CheckXps(PCWSTR Path)
{
    static const UINT Expected[2][4] = { {267, 400, 834, 1250}, {400, 267, 1250, 834} };
    IXpsOMObjectFactory *Factory = NULL;
    IXpsOMPackage *Package = NULL;
    IXpsOMDocumentSequence *Sequence;
    IXpsOMDocumentCollection *Documents;
    IXpsOMDocument *Document;
    IXpsOMPageReferenceCollection *Pages;
    IWICImagingFactory *Wic;
    UINT32 Count = 0, i;
    BOOL Ok = TRUE;
    HRESULT hr;

    hr = CoCreateInstance(&CLSID_XpsOMObjectFactory, NULL, CLSCTX_INPROC_SERVER, &IID_IXpsOMObjectFactory, (void **) &Factory);
    if (SUCCEEDED(hr)) hr = IXpsOMObjectFactory_CreatePackageFromFile(Factory, Path, FALSE, &Package);
    if (FAILED(hr)) { printf("cannot open the print output: %08lX\n", hr); return FALSE; }
    CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory, (void **) &Wic);
    IXpsOMPackage_GetDocumentSequence(Package, &Sequence);
    IXpsOMDocumentSequence_GetDocuments(Sequence, &Documents);
    IXpsOMDocumentCollection_GetAt(Documents, 0, &Document);
    IXpsOMDocument_GetPageReferences(Document, &Pages);
    IXpsOMPageReferenceCollection_GetCount(Pages, &Count);
    printf("%u printed pages\n", Count);
    if (Count != 2) Ok = FALSE;
    for (i = 0; i < Count && i < 2; ++i) {
        IXpsOMPageReference *Reference;
        IXpsOMPage *Page;
        IXpsOMPartResources *Resources;
        IXpsOMImageResourceCollection *Images;
        IXpsOMImageResource *Resource;
        IWICBitmapDecoder *Decoder;
        IWICBitmapFrameDecode *Frame;
        IWICBitmapSource *Converted;
        IStream *Stream;
        XPS_SIZE Size;
        UINT32 ImageCount = 0;
        UINT Width = 0, Height = 0;
        DWORD RedCorner = 0, GreenCorner = 0;
        WICRect One = {0, 0, 1, 1};

        IXpsOMPageReferenceCollection_GetAt(Pages, i, &Reference);
        IXpsOMPageReference_GetPage(Reference, &Page);
        IXpsOMPage_GetPageDimensions(Page, &Size);
        IXpsOMPageReference_CollectPartResources(Reference, &Resources);
        IXpsOMPartResources_GetImageResources(Resources, &Images);
        IXpsOMImageResourceCollection_GetCount(Images, &ImageCount);
        if (ImageCount == 1) {
            IXpsOMImageResourceCollection_GetAt(Images, 0, &Resource);
            IXpsOMImageResource_GetStream(Resource, &Stream);
            if (SUCCEEDED(IWICImagingFactory_CreateDecoderFromStream(Wic, Stream, NULL, WICDecodeMetadataCacheOnLoad, &Decoder))) {
                IWICBitmapDecoder_GetFrame(Decoder, 0, &Frame);
                WICConvertBitmapSource(&GUID_WICPixelFormat32bppBGRA, (IWICBitmapSource *) Frame, &Converted);
                IWICBitmapSource_GetSize(Converted, &Width, &Height);
                One.X = i ? Width - 20 : 20; One.Y = 20;
                IWICBitmapSource_CopyPixels(Converted, &One, 4, 4, (BYTE *) &RedCorner);
                One.X = i ? 20 : Width - 20; One.Y = Height - 20;
                IWICBitmapSource_CopyPixels(Converted, &One, 4, 4, (BYTE *) &GreenCorner);
                IWICBitmapSource_Release(Converted);
                IWICBitmapFrameDecode_Release(Frame);
                IWICBitmapDecoder_Release(Decoder);
            }
            IStream_Release(Stream);
            IXpsOMImageResource_Release(Resource);
        }
        printf("page %u: %.2f x %.2f, %u images, %u x %u pixels, %08lX %08lX\n", i, Size.width, Size.height, ImageCount, Width, Height, RedCorner, GreenCorner);
        if (fabs(Size.width - Expected[i][0]) > 0.5 || fabs(Size.height - Expected[i][1]) > 0.5 || ImageCount != 1 ||
            Width != Expected[i][2] || Height != Expected[i][3] || RedCorner != RED || GreenCorner != GREEN) Ok = FALSE;
        IXpsOMImageResourceCollection_Release(Images);
        IXpsOMPartResources_Release(Resources);
        IXpsOMPage_Release(Page);
        IXpsOMPageReference_Release(Reference);
    }
    IXpsOMPageReferenceCollection_Release(Pages);
    IXpsOMDocument_Release(Document);
    IXpsOMDocumentCollection_Release(Documents);
    IXpsOMDocumentSequence_Release(Sequence);
    IWICImagingFactory_Release(Wic);
    IXpsOMPackage_Release(Package);
    IXpsOMObjectFactory_Release(Factory);
    return Ok;
}

static void TestRenderer(ID3D11Device *Device, PCWSTR Path, PCWSTR RealPdf)
{
    typedef HRESULT (STDMETHODCALLTYPE *PFN_SURFACE)(void *, void *, void *, POINT, PARAMS *);
    typedef HRESULT (STDMETHODCALLTYPE *PFN_BITMAPSURFACE)(void *, void *, const void *, void **);
    IDXGIDevice *Dxgi;
    IDXGISurface *Surface;
    ID3D11Texture2D *Texture;
    void *Renderer, *o, *Doc, *Page, *Factory, *D2dDevice, *Dc, *Bitmap;
    PARAMS p;
    POINT Offset = {20, 30};
    IMAGE im;
    HRESULT hr;
    ULONG x, y, Bad;

    printf("\n== PdfCreateRenderer\n");
    CHECK(pCreateRenderer(NULL, &Renderer) == E_INVALIDARG && !Renderer);
    ID3D11Device_QueryInterface(Device, &IID_IDXGIDevice, (void **) &Dxgi);
    CHECK(pCreateRenderer(Dxgi, NULL) == E_INVALIDARG);
    CHECK(pCreateRenderer(Dxgi, &Renderer) == S_OK && Renderer);
    CHECK(QUERY(Renderer, &G_Renderer, &o) == S_OK && o == Renderer && RELEASE(o) == 1);
    CHECK(QUERY(Renderer, &G_Inspectable, &o) == E_NOINTERFACE);
    CHECK(Load(Path, NULL, &Doc) == S_OK && CALLUP(Doc, DocGetPage, 0, &Page) == S_OK);
    ZeroMemory(&p, sizeof(p));

    // RenderPageToSurface
    Texture = NewTexture(Device, 400, 500, 0xFF808080);
    ID3D11Texture2D_QueryInterface(Texture, &IID_IDXGISurface, (void **) &Surface);
#define TO_SURFACE(page, surface, params) (((PFN_SURFACE) SLOT(Renderer, RenderSurface))(Renderer, page, surface, Offset, params))
    CHECK(TO_SURFACE(NULL, Surface, NULL) == E_INVALIDARG && TO_SURFACE(Doc, Surface, NULL) == E_INVALIDARG && TO_SURFACE(Page, NULL, NULL) == E_INVALIDARG);
    CHECK(TO_SURFACE(Page, Surface, NULL) == S_OK);
    ReadTexture(Device, Texture, &im);
    CHECK(Pixel(&im, 19, 29) == 0xFF808080 && Pixel(&im, 25, 35) == RED && Pixel(&im, 120, 130) == WHITE && Pixel(&im, 280, 420) == GREEN && Pixel(&im, 300, 440) == 0xFF808080);
    free(im.Pixels);
    IDXGISurface_Release(Surface);
    ID3D11Texture2D_Release(Texture);

    // Transparent background, as used by PdfCraft. Half transparent white must be premultiplied.
    Texture = NewTexture(Device, 400, 500, 0xFF000080);
    ID3D11Texture2D_QueryInterface(Texture, &IID_IDXGISurface, (void **) &Surface);
    p.Width = 200; p.Height = 300;
    CHECK(TO_SURFACE(Page, Surface, &p) == S_OK);
    ReadTexture(Device, Texture, &im);
    CHECK(Pixel(&im, 25, 35) == RED && Pixel(&im, 120, 130) == 0xFF000080 && Pixel(&im, 215, 325) == GREEN);
    free(im.Pixels);
    p.Background.r = p.Background.g = p.Background.b = 1; p.Background.a = 0.5f;
    CHECK(TO_SURFACE(Page, Surface, &p) == S_OK);
    ReadTexture(Device, Texture, &im);
    x = Pixel(&im, 120, 130);
    printf("half transparent white over dark blue: %08lX\n", x);
    CHECK(((x >> 16) & 255) >= 0x7E && ((x >> 16) & 255) <= 0x82 && (x & 255) >= 0xBE && (x & 255) <= 0xC2);
    free(im.Pixels);
    IDXGISurface_Release(Surface);
    ID3D11Texture2D_Release(Texture);

    // RenderPageToDeviceContext
    Factory = NULL;
    hr = D2D1CreateFactory(D2D1_FACTORY_TYPE_MULTI_THREADED, &G_Factory1, NULL, &Factory);
    if (FAILED(hr)) {
        SKIP("Direct2D 1.1 is not available");
        goto Exit;
    }
    CHECK(CALLPP(Factory, 17, Dxgi, &D2dDevice) == S_OK && CALLUP(D2dDevice, 4, 0, &Dc) == S_OK);
    Texture = NewTexture(Device, 600, 600, 0xFF808080);
    ID3D11Texture2D_QueryInterface(Texture, &IID_IDXGISurface, (void **) &Surface);
    CHECK(CALLPPP(Dc, DcBitmapFromSurface, Surface, NULL, &Bitmap) == S_OK);
    ((PFN_VP) SLOT(Dc, DcSetTarget))(Dc, Bitmap);
#define TO_CONTEXT(page, params) CALLPPP(Renderer, RenderContext, page, Dc, params)
    CHECK(CALLPPP(Renderer, RenderContext, Page, NULL, NULL) == E_INVALIDARG && CALLPPP(Renderer, RenderContext, Page, Renderer, NULL) == E_NOINTERFACE);
    ((PFN_V0) SLOT(Dc, DcBeginDraw))(Dc);
    SetScale(Dc, 1, 1, 10, 10);
    CHECK(TO_CONTEXT(Page, NULL) == S_OK);
    // PdfCraft: large size, scaled down
    ZeroMemory(&p, sizeof(p));
    p.Width = 1112; p.Height = 1667;
    p.Background.r = p.Background.g = p.Background.b = p.Background.a = 1;
    SetScale(Dc, 0.24f, 0.24f, 300, 10);
    CHECK(TO_CONTEXT(Page, &p) == S_OK);
    CHECK(CALLPP(Dc, DcEndDraw, NULL, NULL) == S_OK);
    ReadTexture(Device, Texture, &im);
    CHECK(Pixel(&im, 5, 5) == 0xFF808080 && Pixel(&im, 15, 15) == RED && Pixel(&im, 100, 100) == WHITE && Pixel(&im, 270, 400) == GREEN);
    CHECK(Pixel(&im, 310, 20) == RED && Pixel(&im, 360, 70) == RED && Pixel(&im, 380, 20) == WHITE && Pixel(&im, 560, 400) == GREEN);
    free(im.Pixels);

    // A page which is wider than a texture may be. The parts must fit together.
    p.Width = 20000; p.Height = 200;
    ((PFN_V0) SLOT(Dc, DcBeginDraw))(Dc);
    SetScale(Dc, 0.03f, 1, 0, 0);
    CHECK(TO_CONTEXT(Page, &p) == S_OK);
    // The same without scaling, moved so that the boundary between the parts is visible
    SetScale(Dc, 1, 1, -16100, 300);
    CHECK(TO_CONTEXT(Page, &p) == S_OK);
    CHECK(CALLPP(Dc, DcEndDraw, NULL, NULL) == S_OK);
    ReadTexture(Device, Texture, &im);
    CHECK(Pixel(&im, 10, 10) == RED && Pixel(&im, 590, 190) == GREEN);
    for (Bad = 0, x = 0; x < 600; ++x) { if (Pixel(&im, x, 80) != WHITE) ++Bad; if (Pixel(&im, x, 400) != WHITE) ++Bad; if (Pixel(&im, x, 490) != GREEN) ++Bad; }
    CHECK(Bad == 0);
    free(im.Pixels);

    // Real document: sharp text, no differences between two runs
    if (RealPdf) {
        void *RealDoc, *RealPage;
        IMAGE a, b;
        CHECK(Load(RealPdf, NULL, &RealDoc) == S_OK && CALLUP(RealDoc, DocGetPage, 0, &RealPage) == S_OK);
        CHECK(RenderFile(RealPage, NULL, &a) == S_OK && RenderFile(RealPage, NULL, &b) == S_OK);
        for (Bad = 0, y = 0; y < a.Width * a.Height; ++y) if ((a.Pixels[y] & 0xFF) < 0x40) ++Bad;
        printf("%u x %u, %lu dark pixels\n", a.Width, a.Height, Bad);
        CHECK(Bad > 1000 && !memcmp(a.Pixels, b.Pixels, a.Width * a.Height * 4));
        free(a.Pixels); free(b.Pixels);
        RELEASE(RealPage); RELEASE(RealDoc);
    } else {
        SKIP("no real PDF file was specified");
    }

    // Printing
    {
        WCHAR Out[MAX_PATH];
        IStream *Stream = NULL;
        IWICImagingFactory *Wic = NULL;
        void *PackageFactory = NULL, *Package = NULL, *Control = NULL, *List;
        typedef HRESULT (STDMETHODCALLTYPE *PFN_JOB)(void *, PCWSTR, PCWSTR, IStream *, IStream *, void **);
        typedef HRESULT (STDMETHODCALLTYPE *PFN_CONTROL)(void *, void *, void *, void *, void **);
        typedef HRESULT (STDMETHODCALLTYPE *PFN_ADDPAGE)(void *, void *, D2D1_SIZE_F, void *, void *, void *);
        static const GUID WicFactory2 = {0x317D06E8,0x5F24,0x433D,{0xBD,0xF7,0x79,0xCE,0x68,0xD8,0xAB,0xC2}};
        SIZEF s;
        HMODULE Shlwapi = LoadLibraryW(L"shlwapi.dll");
        typedef HRESULT (WINAPI *PFN_FILESTREAM)(PCWSTR, DWORD, DWORD, BOOL, IStream *, IStream **);
        PFN_FILESTREAM pFileStream = (PFN_FILESTREAM) GetProcAddress(Shlwapi, "SHCreateStreamOnFileEx");

        printf("\n== printing\n");
        wsprintfW(Out, L"%sprint-%u.xps", g_Dir, (unsigned) sizeof(void *) * 8);
        CoCreateInstance(&WicFactory2, NULL, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory, (void **) &Wic);
        CoCreateInstance(&G_PackageFactoryClass, NULL, CLSCTX_INPROC_SERVER, &G_PackageFactory, &PackageFactory);
        pFileStream(Out, STGM_CREATE | STGM_READWRITE, FILE_ATTRIBUTE_NORMAL, TRUE, NULL, &Stream);
        hr = (PackageFactory && Wic && Stream) ? ((PFN_JOB) SLOT(PackageFactory, 3))(PackageFactory,
            L"Microsoft XPS Document Writer", L"VxKex test", Stream, NULL, &Package) : E_FAIL;
        if (FAILED(hr)) {
            printf("CreateDocumentPackageTargetForPrintJob: %08lX\n", hr);
            SKIP("no XPS printer");
        } else {
            hr = ((PFN_CONTROL) SLOT(D2dDevice, 5))(D2dDevice, Wic, Package, NULL, &Control);
            printf("CreatePrintControl: %08lX\n", hr);
            CHECK(hr == S_OK && Control);
            for (x = 0; Control && x < 2; ++x) {
                void *PrintPage;
                D2D1_SIZE_F Size;
                CHECK(CALLUP(Doc, DocGetPage, x, &PrintPage) == S_OK && CALLP(PrintPage, PageSize, &s) == S_OK);
                CALLP(Dc, DcCommandList, &List);
                ((PFN_VP) SLOT(Dc, DcSetTarget))(Dc, List);
                ((PFN_V0) SLOT(Dc, DcBeginDraw))(Dc);
                // The same as PdfCraft does for 300 DPI
                ZeroMemory(&p, sizeof(p));
                p.Width = (UINT32) ceil(s.Width * 300 / 96); p.Height = (UINT32) ceil(s.Height * 300 / 96);
                SetScale(Dc, s.Width / p.Width, s.Height / p.Height, 0, 0);
                CHECK(TO_CONTEXT(PrintPage, &p) == S_OK);
                SetScale(Dc, 1, 1, 0, 0);
                CHECK(CALLPP(Dc, DcEndDraw, NULL, NULL) == S_OK && CALL0(List, 5) == S_OK);
                Size.width = s.Width; Size.height = s.Height;
                CHECK(((PFN_ADDPAGE) SLOT(Control, 3))(Control, List, Size, NULL, NULL, NULL) == S_OK);
                RELEASE(List); RELEASE(PrintPage);
            }
            if (Control) {
                CHECK(CALL0(Control, 4) == S_OK);
                RELEASE(Control);
            }
            RELEASE(Package);
            // The spooler writes the file after the job was closed.
            for (x = 0, y = 0; x < 100 && y == 0; ++x) {
                STATSTG st;
                Sleep(100);
                IStream_Stat(Stream, &st, STATFLAG_NONAME);
                y = st.cbSize.LowPart;
            }
            printf("print output: %lu bytes in %ls\n", y, Out);
            CHECK(y > 1000);
            IStream_Release(Stream);
            Stream = NULL;
            CHECK(CheckXps(Out));
        }
        if (Stream) IStream_Release(Stream);
    }

    ((PFN_VP) SLOT(Dc, DcSetTarget))(Dc, NULL);
    RELEASE(Bitmap);
    IDXGISurface_Release(Surface);
    ID3D11Texture2D_Release(Texture);
    RELEASE(Dc); RELEASE(D2dDevice); RELEASE(Factory);
Exit:
    CHECK(RELEASE(Renderer) == 0);
    RELEASE(Page); RELEASE(Doc);
    IDXGIDevice_Release(Dxgi);
}

static HMODULE LoadBuilt(PCWSTR Directory, PCWSTR Name)
{
    WCHAR Path[MAX_PATH], Actual[MAX_PATH] = L"";
    HMODULE Module;
    wsprintfW(Path, L"%s\\%s", Directory, Name);
    Module = LoadLibraryExW(Path, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (Module) GetModuleFileNameW(Module, Actual, MAX_PATH);
    printf("%ls -> %ls (error %lu)\n", Name, Actual, Module ? 0 : GetLastError());
    // Guard against testing the installed copy by accident.
    if (Module && lstrcmpiW(Path, Actual) != 0) return NULL;
    return Module;
}

int wmain(int argc, wchar_t **argv)
{
    HMODULE KxCom, KxDx, KxPdf;
    ID3D11Device *Device;
    WCHAR Path[MAX_PATH];
    DWORD Start = GetTickCount();

    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc < 2) { printf("usage: %ls <dll directory> [pdf file]\n", argv[0]); return 2; }
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    printf("%u-bit test\n", (unsigned) sizeof(void *) * 8);
    GetModuleFileNameW(NULL, g_Dir, MAX_PATH);
    *(wcsrchr(g_Dir, L'\\') + 1) = 0;
    // A process started through WMI may have a TEMP directory which doesn't exist.
    // The printing system needs it.
    SetEnvironmentVariableW(L"TEMP", g_Dir);
    SetEnvironmentVariableW(L"TMP", g_Dir);
    LoadBuilt(argv[1], L"KexDll.dll");
    KxCom = LoadBuilt(argv[1], L"KxCom.dll");
    KxDx = LoadBuilt(argv[1], L"KxDx.dll");
    if (!KxCom || !KxDx) { printf("[BLOCKED] could not load the freshly built DLLs\n"); return 3; }
    CoInitializeEx(NULL, COINIT_MULTITHREADED);

    pStream = (PFN_STREAM) GetProcAddress(KxCom, "CreateRandomAccessStreamOnFile");
    pCreateString = (PFN_CREATESTRING) GetProcAddress(KxCom, "WindowsCreateString");
    pDeleteString = (PFN_DELETESTRING) GetProcAddress(KxCom, "WindowsDeleteString");
    pGetFactory = (PFN_GETFACTORY) GetProcAddress(KxCom, "RoGetActivationFactory");
    pActivate = (PFN_ACTIVATE) GetProcAddress(KxCom, "RoActivateInstance");
    pCreateDevice = (PFN_D3D11_CREATE_DEVICE) GetProcAddress(KxDx, "D3D11CreateDevice");
    pCreateDeviceAndSwapChain = (PFN_D3D11_CREATE_DEVICE_AND_SWAP_CHAIN) GetProcAddress(KxDx, "D3D11CreateDeviceAndSwapChain");

    CHECK(!GetModuleHandleW(L"KxPdf.dll"));
    TestActivation(KxCom);
    // KxCom has loaded it. This must be the same module.
    KxPdf = GetModuleHandleW(L"KxPdf.dll");
    CHECK(KxPdf && KxPdf == LoadBuilt(argv[1], L"KxPdf.dll"));
    pCreateRenderer = (PFN_CREATERENDERER) GetProcAddress(KxPdf, "PdfCreateRenderer");
    if (!g_Statics || !pCreateRenderer) { printf("[BLOCKED] Windows.Data.Pdf is not available\n"); return 3; }

    TempFile(L"main.pdf", Path);
    CreateMainPdf(Path);
    TestOptions();
    TestDocument(Path);
    TestFiles(Path);
    TestLeaksAndThreads(Path);
    Device = TestWarp();
    if (Device) {
        TestRenderer(Device, Path, argc > 2 ? argv[2] : NULL);
        ID3D11Device_Release(Device);
    } else {
        SKIP("no Direct3D 11 device");
    }
    CHECK(DeleteFileW(Path));

    printf("\n%d passed, %d failed, %d skipped (%lu ms)\n", g_Pass, g_Fail, g_Skip, GetTickCount() - Start);
    return g_Fail ? 1 : 0;
}
