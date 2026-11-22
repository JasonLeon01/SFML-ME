#include <SFML/Graphics/GraphicsBackend.hpp>
#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/RHI/Device.hpp>
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/RenderTexture.hpp>
#include <SFML/Graphics/Shader.hpp>
#include <SFML/Graphics/Sprite.hpp>

#include <catch2/catch_test_macros.hpp>

#include <GraphicsUtil.hpp>
#include <WindowUtil.hpp>
#include <array>

TEST_CASE("[Graphics] Vulkan keeps submitted draws and their descriptor contents ordered", runDisplayTests())
{
    const auto device = sf::rhi::getDevice();
    if (!device || device->backend() != sf::GraphicsBackend::Vulkan)
        SKIP("Requires Vulkan");

    sf::RenderTexture  source({16, 16}, sf::ContextSettings{0, 8, 4});
    sf::RenderTexture  target({32, 16});
    sf::RectangleShape tile({8, 16});
    sf::Shader         shader;
    REQUIRE(shader.loadFromFile("shader-vulkan.frag.spv", sf::Shader::Type::Fragment));
    const sf::Sprite first(source.getTexture());
    sf::Sprite       second(source.getTexture());
    second.setPosition({16, 0});

    // Alternate attachment and sampled use, including across submissions. A later
    // draw changes a uniform while earlier commands still refer to its old value.
    for (unsigned int frame = 0; frame < 4; ++frame)
    {
        const auto left = frame % 2 ? sf::Color::Blue : sf::Color::Red;
        source.clear(sf::Color::Green);
        tile.setFillColor(left);
        source.draw(tile);
        source.display();
        target.clear();
        target.draw(first);
        REQUIRE(device->submit(false));

        source.clear();
        const std::array colors{sf::Glsl::Vec4(0, 0, 1, 1), sf::Glsl::Vec4(0, 1, 0, 1)};
        shader.setUniformArray("shades", colors.data(), colors.size());
        tile.setPosition({8, 0});
        source.draw(tile, &shader);
        shader.setUniform("shades", sf::Glsl::Vec4(1, 0, 0, 1));
        tile.setPosition({0, 0});
        source.draw(tile, &shader);
        source.display();
        target.draw(second);
        target.display();
        REQUIRE(device->submit(false));
        REQUIRE(device->submit(true));

        const auto pixels = target.getTexture().copyToImage();
        REQUIRE(pixels.getSize() == sf::Vector2u(32, 16));
        CHECK(pixels.getPixel({4, 8}) == left);
        CHECK(pixels.getPixel({12, 8}) == sf::Color::Green);
        CHECK(pixels.getPixel({20, 8}) == sf::Color::Yellow);
        CHECK(pixels.getPixel({28, 8}) == sf::Color::Cyan);
    }
}

TEST_CASE("[Graphics] Vulkan buffer writes preserve earlier submitted draws", runDisplayTests())
{
    const auto device = sf::rhi::getDevice();
    if (!device || device->backend() != sf::GraphicsBackend::Vulkan)
        SKIP("Requires Vulkan");

    sf::RenderTexture target({16, 8});
    const auto        renderTarget = sf::rhi::getRenderTarget(target);
    const auto        state        = sf::rhi::getTargetState(target);
    std::array        vertices{sf::Vertex{{0, 0}, sf::Color::Red},
                        sf::Vertex{{0, 8}, sf::Color::Red},
                        sf::Vertex{{8, 0}, sf::Color::Red},
                        sf::Vertex{{8, 8}, sf::Color::Red}};
    const auto        buffer = device->createBuffer(sizeof(vertices));
    REQUIRE(buffer);
    REQUIRE(buffer->upload(vertices.data(), sizeof(vertices)));
    target.clear();
    renderTarget->commands().draw(state, *buffer, 0, vertices.size(), sf::PrimitiveType::TriangleStrip);
    REQUIRE(device->submit(false));
    for (auto& vertex : vertices)
    {
        vertex.position.x += 8;
        vertex.color = sf::Color::Green;
    }
    REQUIRE(buffer->upload(vertices.data(), sizeof(vertices)));
    renderTarget->commands().draw(state, *buffer, 0, vertices.size(), sf::PrimitiveType::TriangleStrip);
    target.display();
    const auto pixels = target.getTexture().copyToImage();
    CHECK(pixels.getPixel({4, 4}) == sf::Color::Red);
    CHECK(pixels.getPixel({12, 4}) == sf::Color::Green);
}
