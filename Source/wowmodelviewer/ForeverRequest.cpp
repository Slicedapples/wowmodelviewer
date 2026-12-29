// SPDX-License-Identifier: GPL-3.0-or-later
#include "ForeverArmory.h"

#include <QEventLoop>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>

bool ForeverArmory::fetch(const QString & link, Options options, CharInfos & out, QString & error)
{
  const QUrl url = endpoint(link);
  if (url.isEmpty())
  {
    error = "Paste a Blizzard Forever character link, including https:// and the character's full name.";
    return false;
  }

  QNetworkAccessManager manager;
  QNetworkRequest request(url);
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
  request.setRawHeader("Accept", "application/json");
  request.setRawHeader("User-Agent", "WoWModelViewer-Forever/1.0");

  QEventLoop loop;
  QTimer timer;
  timer.setSingleShot(true);
  QByteArray body;
  QNetworkReply * reply = manager.get(request); // owned by the local manager
  reply->setReadBufferSize(64 * 1024);
  const auto consume = [&]()
  {
    body += reply->read(MaxBytes + 1 - body.size());
    if (body.size() > MaxBytes && !reply->isFinished())
      reply->abort();
  };
  QObject::connect(reply, &QIODevice::readyRead, &loop, consume);
  QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
  QObject::connect(&timer, &QTimer::timeout, reply, &QNetworkReply::abort);
  timer.start(20000);
  if (!reply->isFinished())
    loop.exec(QEventLoop::ExcludeUserInputEvents);
  const bool timedOut = !timer.isActive();
  timer.stop();

  const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
  if (timedOut)
    error = "The Forever Armory timed out. Try a saved model.json.";
  else if (body.size() > MaxBytes)
    error = "The Forever profile exceeds 4 MiB.";
  else if (status != 0 && status != 200)
    error = QString("Blizzard returned HTTP %1. Check the Forever character link.").arg(status);
  else if (reply->error() != QNetworkReply::NoError || status != 200)
    error = "Could not reach the Forever Armory. Check your connection or open a saved model.json.";
  else
  {
    consume();
    return decode(body, url, options, out, error);
  }
  return false;
}
