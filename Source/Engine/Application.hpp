#include "Systems/System.hpp"
#include "Core/Memory/MasterPtr.hpp"
#include "Render/Renderer.hpp"
#pragma once

namespace RandomEngine::Engine
{

    class Application
    {

    private:
        bool is_running = true;
        
    public:
        
        RandomEngine::Core::Memory::MasterPtr<RandomEngine::Systems::System> system = nullptr;
        RandomEngine::Core::Memory::MasterPtr<RandomEngine::Render::Renderer> renderer = nullptr;
        
        void Init();

        void Run();

        void Destroy();
    };
}