/* mGBA - mode manette (fork DestyNova42/mgba)
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

// Windows: the start-up log begins before anything else of the program, and an abort, an
// uncaught exception or a fatal Qt message write where they came from.
#include "ManetteTrace.h"

#ifdef _WIN32
#include <csignal>
#include <cstdlib>
#include <exception>
#include <typeinfo>

#include <QByteArray>
#include <QString>
#include <QtGlobal>

namespace
{
void WriteStack(const char* why)
{
  ManetteTrace::Write(why);
  void* frames[48];
  const USHORT count = CaptureStackBackTrace(0, 48, frames, nullptr);
  for (USHORT i = 0; i < count; ++i)
  {
    HMODULE module = nullptr;
    char name[MAX_PATH] = "?";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           static_cast<LPCSTR>(frames[i]), &module))
      GetModuleFileNameA(module, name, MAX_PATH);
    const char* base = strrchr(name, '\\');
    char line[400];
    snprintf(line, sizeof(line), "  #%02u %s + 0x%llx", i, base ? base + 1 : name,
             static_cast<unsigned long long>(static_cast<char*>(frames[i]) -
                                             reinterpret_cast<char*>(module)));
    ManetteTrace::Write(line);
  }
}

void OnAbort(int)
{
  WriteStack("ABORT (arret force du programme), pile :");
}

void OnTerminate()
{
  char line[600] = "EXCEPTION non attrapee";
  if (std::exception_ptr e = std::current_exception())
  {
    try
    {
      std::rethrow_exception(e);
    }
    catch (const std::exception& ex)
    {
      snprintf(line, sizeof(line), "EXCEPTION non attrapee (%s) : %s", typeid(ex).name(), ex.what());
    }
    catch (...)
    {
    }
  }
  WriteStack(line);
  signal(SIGABRT, SIG_DFL);
  std::abort();
}

void OnQtMessage(QtMsgType type, const QMessageLogContext&, const QString& text)
{
  if (type == QtFatalMsg || type == QtCriticalMsg)
  {
    const QByteArray utf8 = QString((type == QtFatalMsg ? QStringLiteral("QT FATAL : ") : QStringLiteral("QT : ")) + text).toUtf8();
    ManetteTrace::Write(utf8.constData());
  }
}

__attribute__((constructor(101))) void ManetteTraceEarly()
{
  ManetteTrace::Write("chargement du programme", true);
  SetUnhandledExceptionFilter(ManetteTrace::OnCrash);
  signal(SIGABRT, OnAbort);
  std::set_terminate(OnTerminate);
  qInstallMessageHandler(OnQtMessage);
}
}  // namespace
#endif
