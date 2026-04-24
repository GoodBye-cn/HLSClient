#ifndef TASK_QUEUE_H
#define TASK_QUEUE_H

#include "Task.h"

#include <list>
#include <mutex>

class TaskQueue {
public:
  TaskQueue() = default;
  ~TaskQueue() = default;

  void push(Task::SharedPtr task);
  Task::SharedPtr pop();
  void clear();
  bool empty();
  int size();

private:
  int m_maxSize = 100;
  std::list<Task::SharedPtr> m_tasks;
  std::mutex m_mutex;

  const static char* TAG;
};

#endif // TASK_QUEUE_H