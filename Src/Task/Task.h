#ifndef TASK_H
#define TASK_H

#include <functional>
#include <memory>
#include <string>

class Task {
public:
  using SharedPtr = std::shared_ptr<Task>;
  using Callback = std::function<void()>;

public:
  Task() = default;
  Task(Callback callback) { m_callback = callback; };
  virtual ~Task() = default;
  void setPriority(int priority) { m_priority = priority; };
  int getPriority() const { return m_priority; };

  /**
   * @brief Execute the task
   */
  virtual void execute() {
    if (m_callback != nullptr) {
      m_callback();
    }
  };

protected:
  std::string m_name;
  int m_priority;

private:
  Callback m_callback = nullptr;
};

#endif // TASK_H