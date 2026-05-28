#include <iostream>
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <vector>
#include <cstddef>
#include <cmath>
#include "ShaderClass.h"
#include "Origin.h"

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

struct VertexSquare {
    GLfloat pos[3];
    GLfloat color[4];
};

enum class DrawMode { LINE, CIRCLE };

struct ShapeRecord {
    bool    isCircle;
    int     x0, y0, x1, y1;
    int     cx, cy, r;
    GLfloat color[4];
};

// ---------------------------------------------------------------------------
// Globales
// ---------------------------------------------------------------------------
static GLuint  g_VAO = 0, g_VBO = 0, g_EBO = 0;
static GLsizei g_indexCount = 0;

static int   g_cols = 80;
static int   g_rows = 80;
static float g_cellW = 0.f, g_cellH = 0.f;

static std::vector<VertexSquare> g_verts;
static std::vector<GLuint>       g_indices;
static GLfloat g_bg[4] = { 0.15f, 0.15f, 0.15f, 1.0f };

static ImVec4 g_pickColor = ImVec4(1.f, 0.f, 1.f, 1.f);

static const char* g_colorNames[8] = {
    "Rojo","Verde","Azul","Amarillo","Magenta","Cian","Naranja","Blanco"
};
static ImVec4 g_palette[8] = {
    { 1.f, 0.f, 0.f, 1.f },
    { 0.f, 1.f, 0.f, 1.f },
    { 0.2f,0.5f,1.f, 1.f },
    { 1.f, 1.f, 0.f, 1.f },
    { 1.f, 0.f, 1.f, 1.f },
    { 0.f, 1.f, 1.f, 1.f },
    { 1.f, 0.5f,0.f, 1.f },
    { 1.f, 1.f, 1.f, 1.f },
};

static DrawMode g_mode = DrawMode::CIRCLE;
static bool     g_waitSecond = false;
static int      g_firstX = 0, g_firstY = 0;

static std::vector<ShapeRecord> g_shapes;

// ---------------------------------------------------------------------------
// GPU
// ---------------------------------------------------------------------------
static void BuildGridGeometry()
{
    g_verts.clear();
    g_indices.clear();
    g_verts.reserve((size_t)g_cols * g_rows * 4);
    g_indices.reserve((size_t)g_cols * g_rows * 6);

    g_cellW = 2.f / g_cols;
    g_cellH = 2.f / g_rows;

    for (int y = 0; y < g_rows; ++y) {
        for (int x = 0; x < g_cols; ++x) {
            float cx = -1.f + (x + .5f) * g_cellW;
            float cy = -1.f + (y + .5f) * g_cellH;
            float hw = g_cellW * .5f, hh = g_cellH * .5f;

            VertexSquare v0 = { {cx + hw,cy + hh,0},{g_bg[0],g_bg[1],g_bg[2],g_bg[3]} };
            VertexSquare v1 = { {cx + hw,cy - hh,0},{g_bg[0],g_bg[1],g_bg[2],g_bg[3]} };
            VertexSquare v2 = { {cx - hw,cy - hh,0},{g_bg[0],g_bg[1],g_bg[2],g_bg[3]} };
            VertexSquare v3 = { {cx - hw,cy + hh,0},{g_bg[0],g_bg[1],g_bg[2],g_bg[3]} };

            GLuint base = (GLuint)g_verts.size();
            g_verts.push_back(v0); g_verts.push_back(v1);
            g_verts.push_back(v2); g_verts.push_back(v3);
            g_indices.push_back(base + 0); g_indices.push_back(base + 1); g_indices.push_back(base + 2);
            g_indices.push_back(base + 0); g_indices.push_back(base + 2); g_indices.push_back(base + 3);
        }
    }
}

static void UploadGrid()
{
    if (g_VAO) {
        glDeleteVertexArrays(1, &g_VAO);
        glDeleteBuffers(1, &g_VBO);
        glDeleteBuffers(1, &g_EBO);
        g_VAO = g_VBO = g_EBO = 0;
    }
    glGenVertexArrays(1, &g_VAO); glGenBuffers(1, &g_VBO); glGenBuffers(1, &g_EBO);
    glBindVertexArray(g_VAO);
    glBindBuffer(GL_ARRAY_BUFFER, g_VBO);
    glBufferData(GL_ARRAY_BUFFER, g_verts.size() * sizeof(VertexSquare), g_verts.data(), GL_DYNAMIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g_EBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, g_indices.size() * sizeof(GLuint), g_indices.data(), GL_STATIC_DRAW);
    GLsizei stride = (GLsizei)sizeof(VertexSquare);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (GLvoid*)offsetof(VertexSquare, pos));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, stride, (GLvoid*)offsetof(VertexSquare, color));
    glEnableVertexAttribArray(1);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    g_indexCount = (GLsizei)g_indices.size();
}

// ---------------------------------------------------------------------------
// Pintar celda
// ---------------------------------------------------------------------------
static void SetCell(int px, int py, const GLfloat col[4])
{
    if (px < 0 || px >= g_cols || py < 0 || py >= g_rows) return;
    size_t base = (size_t(py) * g_cols + size_t(px)) * 4;
    for (int i = 0;i < 4;i++) {
        g_verts[base + i].color[0] = col[0];
        g_verts[base + i].color[1] = col[1];
        g_verts[base + i].color[2] = col[2];
        g_verts[base + i].color[3] = col[3];
    }
}

static void ImVec4ToGL(const ImVec4& v, GLfloat out[4])
{
    out[0] = v.x; out[1] = v.y; out[2] = v.z; out[3] = v.w;
}

// ---------------------------------------------------------------------------
// Bresenham — linea
// ---------------------------------------------------------------------------
static void DrawLine(int x0, int y0, int x1, int y1, const GLfloat col[4])
{
    int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    while (true) {
        SetCell(x0, y0, col);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy;x0 += sx; }
        if (e2 <= dx) { err += dx;y0 += sy; }
    }
}

// ---------------------------------------------------------------------------
// Bresenham — circulo
// ---------------------------------------------------------------------------
static void DrawCircle(int cx, int cy, int r, const GLfloat col[4])
{
    if (r <= 0) return;
    auto p8 = [&](int dx, int dy) {
        SetCell(cx + dx, cy + dy, col); SetCell(cx - dx, cy + dy, col);
        SetCell(cx + dx, cy - dy, col); SetCell(cx - dx, cy - dy, col);
        SetCell(cx + dy, cy + dx, col); SetCell(cx - dy, cy + dx, col);
        SetCell(cx + dy, cy - dx, col); SetCell(cx - dy, cy - dx, col);
        };
    int x = 0, y = r, d = 3 - 2 * r;
    while (y >= x) { p8(x, y); if (d <= 0)d += 4 * x + 6; else { d += 4 * (x - y) + 10;--y; } ++x; }
}

// ---------------------------------------------------------------------------
// Repinta todo
// ---------------------------------------------------------------------------
static void RepaintAll()
{
    BuildGridGeometry();
    for (auto& s : g_shapes) {
        if (s.isCircle) DrawCircle(s.cx, s.cy, s.r, s.color);
        else            DrawLine(s.x0, s.y0, s.x1, s.y1, s.color);
    }
    UploadGrid();
}

// ---------------------------------------------------------------------------
// Pixel -> celda
// ---------------------------------------------------------------------------
static void PixelToCell(GLFWwindow* w, double px, double py, int& col, int& row)
{
    int W, H; glfwGetFramebufferSize(w, &W, &H);
    col = (int)(px / W * g_cols);
    row = (int)((1.0 - py / H) * g_rows);
    col = std::max(0, std::min(g_cols - 1, col));
    row = std::max(0, std::min(g_rows - 1, row));
}

// ---------------------------------------------------------------------------
// Resize
// ---------------------------------------------------------------------------
static void framebuffer_size_callback(GLFWwindow*, int w, int h)
{
    glViewport(0, 0, w, h);
    RepaintAll();
}

// ===========================================================================
// main
// ===========================================================================
int main()
{
    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(800, 600, "Bresenham Paint", nullptr, nullptr);
    if (!window) { std::cerr << "Error GLFW\n"; glfwTerminate(); return -1; }
    glfwMakeContextCurrent(window);
    gladLoadGL();

    // ---- ImGui PRIMERO antes de cualquier callback ----
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    ImGui::StyleColorsDark();

    // Estos instalan sus propios callbacks internamente
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);

    ShaderClass shader("vertex.vs", "fragment.fs");
    Origin origin;

    // Lineas estaticas de base
    ShapeRecord l1 = { false,25,12,70,25,0,0,0,{1,0,0,1} };
    ShapeRecord l2 = { false,70,55,10,45,0,0,0,{0,0,1,1} };
    ShapeRecord l3 = { false,20,10,25,40,0,0,0,{0,1,0,1} };
    g_shapes.push_back(l1);
    g_shapes.push_back(l2);
    g_shapes.push_back(l3);

    RepaintAll();
    glClearColor(0.1f, 0.1f, 0.1f, 1.f);

    while (!glfwWindowShouldClose(window))
    {
        glfwPollEvents();

        // ---- Nueva frame ImGui ----
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        // ---- Panel ImGui ----
        ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(220, 0), ImGuiCond_Always);
        ImGui::Begin("Bresenham Paint", nullptr,
            ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove);

        ImGui::Text("Modo:");
        if (ImGui::RadioButton("Circulo", g_mode == DrawMode::CIRCLE))
        {
            g_mode = DrawMode::CIRCLE; g_waitSecond = false;
        }
        ImGui::SameLine();
        if (ImGui::RadioButton("Linea", g_mode == DrawMode::LINE))
        {
            g_mode = DrawMode::LINE; g_waitSecond = false;
        }

        ImGui::Separator();
        ImGui::Text("Paleta rapida:");
        for (int i = 0;i < 8;i++) {
            if (i % 4 != 0) ImGui::SameLine();
            ImGui::PushID(i);
            if (ImGui::ColorButton(g_colorNames[i], g_palette[i],
                ImGuiColorEditFlags_NoTooltip, ImVec2(40, 24)))
                g_pickColor = g_palette[i];
            ImGui::PopID();
        }

        ImGui::Separator();
        ImGui::Text("Color personalizado:");
        ImGui::ColorPicker3("##picker", (float*)&g_pickColor,
            ImGuiColorEditFlags_NoSidePreview |
            ImGuiColorEditFlags_PickerHueWheel);

        ImGui::Text("Color activo:"); ImGui::SameLine();
        ImGui::ColorButton("##active", g_pickColor,
            ImGuiColorEditFlags_NoTooltip, ImVec2(40, 20));

        ImGui::Separator();
        ImGui::TextDisabled("Clic IZQ -> punto 1");
        ImGui::TextDisabled("Clic DER -> punto 2");
        ImGui::Separator();

        if (ImGui::Button("Limpiar trazos", ImVec2(-1, 0))) {
            if (g_shapes.size() > 3) g_shapes.resize(3);
            RepaintAll(); g_waitSecond = false;
        }
        if (ImGui::Button("Borrar todo", ImVec2(-1, 0))) {
            g_shapes.clear(); RepaintAll(); g_waitSecond = false;
        }

        ImGui::Separator();
        if (g_waitSecond)
            ImGui::TextColored(ImVec4(1, 1, 0, 1), "Esperando 2do clic...");
        else
            ImGui::TextColored(ImVec4(0, 1, 0, 1), "Listo");

        ImGui::End();

        // ---- Logica del mouse AQUI en el loop, no en callback ----
        // Solo actua si ImGui NO esta usando el mouse
        if (!io.WantCaptureMouse)
        {
            // Clic izquierdo — primer punto
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            {
                double mx, my; glfwGetCursorPos(window, &mx, &my);
                PixelToCell(window, mx, my, g_firstX, g_firstY);
                g_waitSecond = true;
            }
            // Clic derecho — segundo punto, dibuja
            else if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) && g_waitSecond)
            {
                double mx, my; glfwGetCursorPos(window, &mx, &my);
                int col, row; PixelToCell(window, mx, my, col, row);

                GLfloat col4[4]; ImVec4ToGL(g_pickColor, col4);
                ShapeRecord rec = {};
                for (int i = 0;i < 4;i++) rec.color[i] = col4[i];

                if (g_mode == DrawMode::CIRCLE) {
                    int dx = col - g_firstX, dy = row - g_firstY;
                    int r = (int)std::round(std::sqrt(dx * dx + dy * dy));
                    rec.isCircle = true; rec.cx = g_firstX; rec.cy = g_firstY; rec.r = r;
                }
                else {
                    rec.isCircle = false;
                    rec.x0 = g_firstX; rec.y0 = g_firstY; rec.x1 = col; rec.y1 = row;
                }
                g_shapes.push_back(rec);
                RepaintAll();
                g_waitSecond = false;
            }
        }

        // ---- Render ----
        glClear(GL_COLOR_BUFFER_BIT);
        shader.Activate(shader.ID);
        glBindVertexArray(g_VAO);
        glDrawElements(GL_TRIANGLES, g_indexCount, GL_UNSIGNED_INT, reinterpret_cast<void*>(0));
        origin.draw();

        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        glfwSwapBuffers(window);
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    shader.Delete(shader.ID);
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}