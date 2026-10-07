#include <cstdint>
#include <string>
#include <utility>
#include <vector>

struct Window {
    std::uint32_t id;
    std::string title;
    int x;
    int y;
    int width;
    int height;
    bool visible;
    bool focused;
};

class Graph {
public:
    Graph();
    ~Graph() = default;

    void addNode(const std::string& nodeName);
    void addEdge(const std::string& fromNode, const std::string& toNode);
    void removeNode(const std::string& nodeName);
    void removeEdge(const std::string& fromNode, const std::string& toNode);
    bool hasNode(const std::string& nodeName) const;
    bool hasEdge(const std::string& fromNode, const std::string& toNode) const;
    void addwindow(const std::string& windowName);
    void removewindow(const std::string& windowName);
    std::uint32_t createWindow(const std::string& title, int width = 80, int height = 25);
    bool closeWindow(std::uint32_t id);
    bool focusWindow(std::uint32_t id);
    const std::vector<Window>& windows() const;

private:
    std::vector<std::string> nodes;
    std::vector<std::pair<std::string, std::string>> edges;
    std::vector<Window> windowList;
    std::uint32_t nextWindowId;
};