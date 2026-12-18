// Microsoft's shader tools for the door's checks: the DirectX shader compiler's disassembler and assembler
// (dxcompiler.dll) and the DXIL validator (dxil.dll), from the Windows SDK. WHIWHI_DXC_DIR names another folder.

#pragma once

#include <windows.h>

#include <dxcapi.h>

#include <cstdio>
#include <string>

namespace door_check
{
template <typename T> void release(T *&object)
{
    if (object)
    {
        object->Release();
        object = nullptr;
    }
}

struct Microsoft
{
    IDxcUtils *utils = nullptr;
    IDxcCompiler *compiler = nullptr;
    IDxcAssembler *assembler = nullptr;
    IDxcValidator *validator = nullptr;
};

inline std::wstring dxc_folder()
{
    wchar_t folder[MAX_PATH] = {};
    const DWORD n = GetEnvironmentVariableW(L"WHIWHI_DXC_DIR", folder, MAX_PATH);
    if (n > 0 && n < MAX_PATH)
    {
        std::wstring path = folder;
        if (path.back() != L'\\')
            path += L'\\';
        return path;
    }
    return L"C:\\Program Files (x86)\\Windows Kits\\10\\bin\\10.0.26100.0\\x64\\";
}

inline bool load_microsoft(Microsoft &tools)
{
    const std::wstring folder = dxc_folder();
    HMODULE compiler = LoadLibraryW((folder + L"dxcompiler.dll").c_str());
    HMODULE validator = LoadLibraryW((folder + L"dxil.dll").c_str());
    if (!compiler || !validator)
    {
        std::printf("Microsoft's shader compiler or validator is not in %ls (WHIWHI_DXC_DIR names another folder)\n",
                    folder.c_str());
        return false;
    }
    auto create = reinterpret_cast<DxcCreateInstanceProc>(GetProcAddress(compiler, "DxcCreateInstance"));
    auto create_validator = reinterpret_cast<DxcCreateInstanceProc>(GetProcAddress(validator, "DxcCreateInstance"));
    return create && create_validator && SUCCEEDED(create(CLSID_DxcUtils, IID_PPV_ARGS(&tools.utils))) &&
           SUCCEEDED(create(CLSID_DxcCompiler, IID_PPV_ARGS(&tools.compiler))) &&
           SUCCEEDED(create(CLSID_DxcAssembler, IID_PPV_ARGS(&tools.assembler))) &&
           SUCCEEDED(create_validator(CLSID_DxcValidator, IID_PPV_ARGS(&tools.validator)));
}

inline std::string words_of(IDxcOperationResult *result)
{
    std::string words;
    IDxcBlobEncoding *errors = nullptr;
    if (result && SUCCEEDED(result->GetErrorBuffer(&errors)) && errors && errors->GetBufferSize())
        words.assign(static_cast<const char *>(errors->GetBufferPointer()), errors->GetBufferSize());
    release(errors);
    while (!words.empty() && (words.back() == '\n' || words.back() == '\r' || words.back() == '\0'))
        words.pop_back();
    return words;
}

// A blob holding a copy of the bytes.
inline IDxcBlob *blob_of(Microsoft &tools, const void *data, size_t size)
{
    IDxcBlobEncoding *blob = nullptr;
    tools.utils->CreateBlob(data, static_cast<UINT32>(size), DXC_CP_ACP, &blob);
    return blob;
}

// Microsoft's assembler: the module text to a container (not validated yet).
inline IDxcBlob *assemble(Microsoft &tools, const std::string &text, std::string &words)
{
    IDxcBlobEncoding *source = nullptr;
    tools.utils->CreateBlob(text.data(), static_cast<UINT32>(text.size()), DXC_CP_UTF8, &source);
    IDxcOperationResult *result = nullptr;
    HRESULT status = E_FAIL;
    const HRESULT hr = tools.assembler->AssembleToContainer(source, &result);
    if (result)
        result->GetStatus(&status);
    IDxcBlob *container = nullptr;
    if (SUCCEEDED(hr) && SUCCEEDED(status))
        result->GetResult(&container);
    else
        words = words_of(result);
    release(result);
    release(source);
    return container;
}

// Microsoft's validator; with sign, a valid container is signed in place.
inline bool validate(Microsoft &tools, IDxcBlob *container, std::string &words, bool sign = true)
{
    IDxcOperationResult *result = nullptr;
    HRESULT status = E_FAIL;
    const HRESULT hr =
        tools.validator->Validate(container, sign ? DxcValidatorFlags_InPlaceEdit : DxcValidatorFlags_Default, &result);
    if (result)
        result->GetStatus(&status);
    words = words_of(result);
    release(result);
    return SUCCEEDED(hr) && SUCCEEDED(status);
}

// Microsoft's disassembler: a container to the module's text. hr says why there is none.
inline std::string disassemble(Microsoft &tools, IDxcBlob *container, HRESULT *hr_out = nullptr)
{
    std::string text;
    IDxcBlobEncoding *printed = nullptr;
    const HRESULT hr = tools.compiler->Disassemble(container, &printed);
    if (SUCCEEDED(hr) && printed)
        text.assign(static_cast<const char *>(printed->GetBufferPointer()), printed->GetBufferSize());
    release(printed);
    while (!text.empty() && text.back() == '\0')
        text.pop_back();
    if (hr_out)
        *hr_out = hr;
    return text;
}
} // namespace door_check
