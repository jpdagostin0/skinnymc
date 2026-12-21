// SPDX-License-Identifier: GPL-3.0-only
#include <QTest>

#include <Markdown.h>

class MarkdownTest : public QObject {
    Q_OBJECT

   private slots:
    void test_basic()
    {
        const QString html = markdownToHTML("# Title\n\nSome **bold** text with a [link](https://example.org).\n\n- one\n- two\n");
        QVERIFY(!html.contains("<body"));
        QVERIFY(html.contains("Title"));
        QVERIFY(html.contains("font-weight") || html.contains("<b>") || html.contains("<strong>"));
        QVERIFY(html.contains("href=\"https://example.org\""));
        QVERIFY(html.contains("<li"));
    }

    void test_image()
    {
        const QString html = markdownToHTML("![logo](https://cdn.modrinth.com/icon.png)");
        QVERIFY(html.contains("https://cdn.modrinth.com/icon.png"));
        QVERIFY(html.contains("<img"));
    }

    void test_rawHtml()
    {
        const QString html = markdownToHTML("<p align=\"center\"><img src=\"https://example.org/banner.png\"></p>\n\nText");
        QVERIFY(html.contains("https://example.org/banner.png"));
        QVERIFY(html.contains("Text"));
    }
};

QTEST_GUILESS_MAIN(MarkdownTest)

#include "Markdown_test.moc"
