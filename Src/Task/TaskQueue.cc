#include "TaskQueue.h"

#include "Task/Task.h"
#include <Log/Log.h>

const char *TaskQueue::TAG = "TaskQueue";

void TaskQueue::push(Task::SharedPtr task) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_tasks.size() >= m_maxSize) {
    WARN(TAG, "TaskQueue is full, drop task");
    return;
  }
  m_tasks.push_back(task);
}

Task::SharedPtr TaskQueue::pop() {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_tasks.empty()) {
    return nullptr;
  }
  Task::SharedPtr task = m_tasks.front();
  m_tasks.pop_front();
  return task;
}

void TaskQueue::clear() {
  std::lock_guard<std::mutex> lock(m_mutex);
  m_tasks.clear();
}

bool TaskQueue::empty() {
  std::lock_guard<std::mutex> lock(m_mutex);
  return m_tasks.empty();
}

int TaskQueue::size() {
  std::lock_guard<std::mutex> lock(m_mutex);
  return m_tasks.size();
}