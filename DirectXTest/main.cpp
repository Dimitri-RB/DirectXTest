#include <windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl.h>
#include <d3dcompiler.h>
#include <cstring>
#include <cmath>
#pragma comment(lib, "d3dcompiler.lib")


const char* vsCode =
"struct VSInput { float3 pos : POSITION; float3 col : COLOR; };"
"struct PSInput { float4 pos : SV_POSITION; float3 col : COLOR; };"

"cbuffer Transform : register(b0) { float4x4 mvp; };"

"PSInput main(VSInput input) {"
"  PSInput o;"
"  o.pos = mul(float4(input.pos, 1.0), mvp);"
"  o.col = input.col;"
"  return o;"
"}";

const char* psCode =
"struct PSInput { float4 pos : SV_POSITION; float3 col : COLOR; };"
"float4 main(PSInput input) : SV_TARGET {"
"  return float4(input.col, 1.0);"
"}";

//includes

using namespace Microsoft::WRL;

ComPtr<ID3D12Device> device;
ComPtr<ID3D12Resource> vertexBuffer;
D3D12_VERTEX_BUFFER_VIEW vertexBufferView;

struct TransformData {
    float m[16];
};

float posX = 0.0f;
float posY = 0.0f;
float rotation = 0.0f;
struct Vertex {
    float x, y, z;
    float r, g, b;
};

void CreateVertexBuffer()
{
    Vertex quad[] = {
        // Triângulo 1
        { -0.5f,  0.5f, 0.0f, 1,0,0 },
        {  0.5f,  0.5f, 0.0f, 0,1,0 },
        { -0.5f, -0.5f, 0.0f, 0,0,1 },

        // Triângulo 2
        {  0.5f,  0.5f, 0.0f, 0,1,0 },
        {  0.5f, -0.5f, 0.0f, 1,1,0 },
        { -0.5f, -0.5f, 0.0f, 1,0,1 }
    };

    const UINT bufferSize = sizeof(quad);

    D3D12_HEAP_PROPERTIES heapProps = {};
    heapProps.Type = D3D12_HEAP_TYPE_UPLOAD;

    D3D12_RESOURCE_DESC desc = {};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = bufferSize;
    desc.Height = 1;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.SampleDesc.Count = 1;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    

    device->CreateCommittedResource(
        &heapProps,
        D3D12_HEAP_FLAG_NONE,
        &desc,
        D3D12_RESOURCE_STATE_GENERIC_READ,
        nullptr,
        IID_PPV_ARGS(&vertexBuffer)
    );

    void* pData;
    vertexBuffer->Map(0, nullptr, &pData);
    memcpy(pData, quad, bufferSize);
    vertexBuffer->Unmap(0, nullptr);

    vertexBufferView.BufferLocation = vertexBuffer->GetGPUVirtualAddress();
    vertexBufferView.StrideInBytes = sizeof(Vertex);
    vertexBufferView.SizeInBytes = bufferSize;
}
ComPtr<ID3D12Resource> constantBuffer;
UINT8* cbvDataBegin;


void CreateConstantBuffer()
{
   
    D3D12_HEAP_PROPERTIES heapProps = {};
    heapProps.Type = D3D12_HEAP_TYPE_UPLOAD;

    D3D12_RESOURCE_DESC desc = {};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = 256; // alinhamento obrigatório
    desc.Height = 1;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.SampleDesc.Count = 1;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

    device->CreateCommittedResource(
        &heapProps,
        D3D12_HEAP_FLAG_NONE,
        &desc,
        D3D12_RESOURCE_STATE_GENERIC_READ,
        nullptr,
        IID_PPV_ARGS(&constantBuffer)
    );

    constantBuffer->Map(0, nullptr, reinterpret_cast<void**>(&cbvDataBegin));
}

void InitD3D() {
    HRESULT hr = D3D12CreateDevice(
        nullptr,
        D3D_FEATURE_LEVEL_11_0,
        IID_PPV_ARGS(&device)
    );

    if (FAILED(hr)) {
        MessageBoxW(nullptr, L"Falha ao criar o Device DirectX 12", L"Erro", MB_OK);
        exit(1);
    }
}
ComPtr<ID3D12CommandQueue> commandQueue;



void CreateCommandQueue()
{
    D3D12_COMMAND_QUEUE_DESC queueDesc = {};

    queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    queueDesc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;

    device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&commandQueue));
}

ComPtr<IDXGISwapChain3> swapChain;

void CreateSwapChain(HWND hwnd)
{
    ComPtr<IDXGIFactory4> factory;

    CreateDXGIFactory1(IID_PPV_ARGS(&factory));

    DXGI_SWAP_CHAIN_DESC1 scDesc = {};
    scDesc.BufferCount = 2;
    scDesc.Width = 800;
    scDesc.Height = 600;
    scDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    scDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    scDesc.SampleDesc.Count = 1;

    ComPtr<IDXGISwapChain1> tempSwapChain;

    factory->CreateSwapChainForHwnd(
        commandQueue.Get(),
        hwnd,
        &scDesc,
        nullptr,
        nullptr,
        &tempSwapChain
    );

    tempSwapChain.As(&swapChain);
}

ComPtr<ID3D12DescriptorHeap> rtvHeap;
ComPtr<ID3D12Resource> renderTargets[2];
UINT rtvDescriptorSize;

void CreateRenderTarget()
{
    D3D12_DESCRIPTOR_HEAP_DESC heapDesc = {};
    heapDesc.NumDescriptors = 2;
    heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    heapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;

    device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&rtvHeap));

    rtvDescriptorSize = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

    D3D12_CPU_DESCRIPTOR_HANDLE handle = rtvHeap->GetCPUDescriptorHandleForHeapStart();

    for (UINT i = 0; i < 2; i++)
    {
        swapChain->GetBuffer(i, IID_PPV_ARGS(&renderTargets[i]));

        device->CreateRenderTargetView(renderTargets[i].Get(), nullptr, handle);

        handle.ptr += rtvDescriptorSize;
    }
}
ComPtr<ID3D12CommandAllocator> commandAllocator;
ComPtr<ID3D12GraphicsCommandList> commandList;

void CreateCommandList()
{
    device->CreateCommandAllocator(
        D3D12_COMMAND_LIST_TYPE_DIRECT,
        IID_PPV_ARGS(&commandAllocator)
    );

    device->CreateCommandList(
        0,
        D3D12_COMMAND_LIST_TYPE_DIRECT,
        commandAllocator.Get(),
        nullptr,
        IID_PPV_ARGS(&commandList)
    );

    commandList->Close();
}

ComPtr<ID3D12PipelineState> pipelineState;
ComPtr<ID3D12RootSignature> rootSignature;

void CreateRootSignature()
{
    // 🔥 parâmetro: Constant Buffer (b0)
    D3D12_ROOT_PARAMETER param = {};
    param.ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    param.Descriptor.ShaderRegister = 0;
    param.ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;

    // 🔥 descrição da root signature
    D3D12_ROOT_SIGNATURE_DESC desc = {};
    desc.NumParameters = 1;
    desc.pParameters = &param;
    desc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

    ComPtr<ID3DBlob> signature;
    ComPtr<ID3DBlob> error;

    D3D12SerializeRootSignature(
        &desc,
        D3D_ROOT_SIGNATURE_VERSION_1,
        &signature,
        &error
    );

    device->CreateRootSignature(
        0,
        signature->GetBufferPointer(),
        signature->GetBufferSize(),
        IID_PPV_ARGS(&rootSignature)
    );
}
D3D12_INPUT_ELEMENT_DESC inputLayout[] = {
    { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,
      D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },

    { "COLOR", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12,
      D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }
};

void CreatePipeline()
{
    CreateRootSignature();

    ComPtr<ID3DBlob> vsBlob, psBlob;

    D3DCompile(vsCode, strlen(vsCode), nullptr, nullptr, nullptr,
        "main", "vs_5_0", 0, 0, &vsBlob, nullptr);

    D3DCompile(psCode, strlen(psCode), nullptr, nullptr, nullptr,
        "main", "ps_5_0", 0, 0, &psBlob, nullptr);

    D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc = {};
    psoDesc.InputLayout = { inputLayout, _countof(inputLayout) };
    psoDesc.pRootSignature = rootSignature.Get();

    psoDesc.VS = { vsBlob->GetBufferPointer(), vsBlob->GetBufferSize() };
    psoDesc.PS = { psBlob->GetBufferPointer(), psBlob->GetBufferSize() };

    psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

    psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
    psoDesc.NumRenderTargets = 1;

    psoDesc.SampleDesc.Count = 1;

    psoDesc.SampleMask = UINT_MAX;

    D3D12_RASTERIZER_DESC rasterizer = {};
    rasterizer.FillMode = D3D12_FILL_MODE_SOLID;
    rasterizer.CullMode = D3D12_CULL_MODE_BACK;
    rasterizer.DepthClipEnable = TRUE;

    D3D12_BLEND_DESC blend = {};
    blend.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;

    psoDesc.RasterizerState = rasterizer;
    psoDesc.BlendState = blend;

    device->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&pipelineState));

}


void Render()
{
    // 🔥 INPUT
    if (GetAsyncKeyState(VK_LEFT) & 0x8000)  posX -= 0.01f;
    if (GetAsyncKeyState(VK_RIGHT) & 0x8000) posX += 0.01f;
    if (GetAsyncKeyState(VK_UP) & 0x8000)    posY += 0.01f;
    if (GetAsyncKeyState(VK_DOWN) & 0x8000)  posY -= 0.01f;

    if (GetAsyncKeyState('A') & 0x8000) rotation -= 0.02f;
    if (GetAsyncKeyState('D') & 0x8000) rotation += 0.02f;

    commandAllocator->Reset();
    commandList->Reset(commandAllocator.Get(), nullptr);

    UINT frameIndex = swapChain->GetCurrentBackBufferIndex();

    // 🔥 TRANSITION → RENDER TARGET
    D3D12_RESOURCE_BARRIER barrier = {};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = renderTargets[frameIndex].Get();
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;

    commandList->ResourceBarrier(1, &barrier);

    D3D12_CPU_DESCRIPTOR_HANDLE handle = rtvHeap->GetCPUDescriptorHandleForHeapStart();
    handle.ptr += frameIndex * rtvDescriptorSize;

    float clearColor[] = { 0.2f, 0.8f, 0.2f, 1.0f };

    // # MATRIZ
    float cosR = std::cos(rotation);
    float sinR = std::sin(rotation);

    TransformData transform = {
        cosR, -sinR, 0, 0,
        sinR,  cosR, 0, 0,
        0,     0,    1, 0,
        posX,  posY, 0, 1
    };

    memcpy(cbvDataBegin, &transform, sizeof(transform));

    commandList->OMSetRenderTargets(1, &handle, FALSE, nullptr);
    commandList->ClearRenderTargetView(handle, clearColor, 0, nullptr);

    // 🔥 VIEWPORT + SCISSOR
    D3D12_VIEWPORT viewport = { 0, 0, 800, 600, 0.0f, 1.0f };
    D3D12_RECT scissorRect = { 0, 0, 800, 600 };

    commandList->RSSetViewports(1, &viewport);
    commandList->RSSetScissorRects(1, &scissorRect);

    // 🔥 PIPELINE
    commandList->SetPipelineState(pipelineState.Get());
    commandList->SetGraphicsRootSignature(rootSignature.Get());

    commandList->SetGraphicsRootConstantBufferView(
        0,
        constantBuffer->GetGPUVirtualAddress()
    );

    commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    commandList->IASetVertexBuffers(0, 1, &vertexBufferView);

    // 🔥 DRAW
    commandList->DrawInstanced(6, 1, 0, 0);

    // 🔥 TRANSITION → PRESENT
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;

    commandList->ResourceBarrier(1, &barrier);

    commandList->Close();

    ID3D12CommandList* lists[] = { commandList.Get() };
    commandQueue->ExecuteCommandLists(1, lists);

    swapChain->Present(1, 0);
}



LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow)
{



    const wchar_t CLASS_NAME[] = L"MinhaJanela";

    WNDCLASSW wc = {};
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = CLASS_NAME;

    RegisterClassW(&wc);

    HWND hwnd = CreateWindowExW(
        0,
        CLASS_NAME,
        L"Janela DirectX",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 800, 600,
        nullptr,
        nullptr,
        hInstance,
        nullptr
    );


    ShowWindow(hwnd, nCmdShow);


 





    InitD3D();
    CreateCommandQueue();
    CreateSwapChain(hwnd);
    CreateRenderTarget();
    CreateCommandList();
    CreateVertexBuffer(); 
    CreatePipeline();  
    CreateConstantBuffer();



    MSG msg = {};

    while (GetMessage(&msg, nullptr, 0, 0))
    {
        TranslateMessage(&msg);
        DispatchMessage(&msg); 
        
        Render();
    }

    return 0;
}


int main()
{
    return wWinMain(GetModuleHandle(NULL), nullptr, GetCommandLineW(), SW_SHOWDEFAULT);
}

