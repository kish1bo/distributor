#include "windowmng.h"

#include <algorithm>

Graph::Graph() : nextWindowId(1) {}

void Graph::addNode(const std::string& nodeName) {
	if (!hasNode(nodeName)) nodes.push_back(nodeName);
}

void Graph::addEdge(const std::string& fromNode, const std::string& toNode) {
	addNode(fromNode);
	addNode(toNode);
	if (!hasEdge(fromNode, toNode)) edges.emplace_back(fromNode, toNode);
}

void Graph::removeNode(const std::string& nodeName) {
	nodes.erase(std::remove(nodes.begin(), nodes.end(), nodeName), nodes.end());
	edges.erase(std::remove_if(edges.begin(), edges.end(), [&](const auto& edge) {
		return edge.first == nodeName || edge.second == nodeName;
	}), edges.end());
}

void Graph::removeEdge(const std::string& fromNode, const std::string& toNode) {
	edges.erase(std::remove(edges.begin(), edges.end(), std::make_pair(fromNode, toNode)), edges.end());
}

bool Graph::hasNode(const std::string& nodeName) const {
	return std::find(nodes.begin(), nodes.end(), nodeName) != nodes.end();
}

bool Graph::hasEdge(const std::string& fromNode, const std::string& toNode) const {
	return std::find(edges.begin(), edges.end(), std::make_pair(fromNode, toNode)) != edges.end();
}

void Graph::addwindow(const std::string& windowName) { createWindow(windowName); }

void Graph::removewindow(const std::string& windowName) {
	windowList.erase(std::remove_if(windowList.begin(), windowList.end(), [&](const Window& window) {
		return window.title == windowName;
	}), windowList.end());
}

std::uint32_t Graph::createWindow(const std::string& title, int width, int height) {
	for (auto& window : windowList) window.focused = false;
	windowList.push_back({nextWindowId++, title, 0, 0, width, height, true, true});
	return windowList.back().id;
}

bool Graph::closeWindow(std::uint32_t id) {
	const auto oldSize = windowList.size();
	windowList.erase(std::remove_if(windowList.begin(), windowList.end(),
		[id](const Window& window) { return window.id == id; }), windowList.end());
	return oldSize != windowList.size();
}

bool Graph::focusWindow(std::uint32_t id) {
	bool found = false;
	for (auto& window : windowList) {
		window.focused = window.id == id;
		found = found || window.focused;
	}
	return found;
}

const std::vector<Window>& Graph::windows() const { return windowList; }
