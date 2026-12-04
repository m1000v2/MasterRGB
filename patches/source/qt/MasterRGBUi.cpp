/*---------------------------------------------------------*\
| MasterRGBUi.cpp                                           |
|                                                           |
|   MasterRGB pages, branding and navigation                |
|                                                           |
|   This file is part of the MasterRGB project              |
|   SPDX-License-Identifier: GPL-2.0-only                   |
\*---------------------------------------------------------*/

#include <QApplication>
#include <QMainWindow>
#include <QTabWidget>
#include <QTabBar>
#include <QWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QFrame>
#include <QIcon>
#include <QFile>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDesktopServices>
#include <QUrl>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QStandardPaths>
#include <QTimer>
#include <QComboBox>
#include <QSystemTrayIcon>
#include <QCoreApplication>
#include <QStyle>
#include <QMetaObject>
#include <QMessageBox>
#include <QPixmap>
#include <QScrollArea>
#include <QSizePolicy>
#include <QProgressBar>
#include <QSysInfo>
#include <QColorDialog>
#include <QButtonGroup>
#include <QColor>
#include <algorithm>

#include "MasterRGBUi.h"
#include "MasterRGBTheme.h"
#include "MasterRGBVersion.h"
#include "MasterRGBUpdate.h"
#include "TabLabel.h"
#include "OpenRGBFont.h"
#include "ResourceManager.h"
#include "RGBController.h"

#define MASTERRGB_DEFAULT_REPO "m1000v2/MasterRGB"

namespace
{
    QString ReadLastProfileName()
    {
        const QStringList paths = {
            qEnvironmentVariable("APPDATA") + "/OpenRGB/MasterRGB_LastProfile.txt",
            qEnvironmentVariable("APPDATA") + "/MasterRGB/MasterRGB_LastProfile.txt",
            QCoreApplication::applicationDirPath() + "/MasterRGB_LastProfile.txt"
        };

        for(const QString& path : paths)
        {
            QFile file(path);
            if(file.exists() && file.open(QIODevice::ReadOnly | QIODevice::Text))
            {
                QString profile = QString::fromUtf8(file.readAll()).trimmed();
                if(profile.endsWith(".orp", Qt::CaseInsensitive))
                {
                    profile.chop(4);
                }
                if(!profile.isEmpty())
                {
                    return profile;
                }
            }
        }

        return QString();
    }

    void SaveLastProfileName(const QString& name)
    {
        QString cleanName = name.trimmed();
        if(cleanName.endsWith(".orp", Qt::CaseInsensitive))
        {
            cleanName.chop(4);
        }
        if(cleanName.isEmpty())
        {
            return;
        }

        const QStringList dirs = {
            qEnvironmentVariable("APPDATA") + "/OpenRGB",
            qEnvironmentVariable("APPDATA") + "/MasterRGB"
        };

        for(const QString& dirPath : dirs)
        {
            QDir dir(dirPath);
            if(!dir.exists())
            {
                dir.mkpath(".");
            }
            QFile file(dirPath + "/MasterRGB_LastProfile.txt");
            if(file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate))
            {
                file.write(cleanName.toUtf8());
                file.close();
            }
        }
    }
    QString SupportFilePath()
    {
        const QString userPath = MasterRGBTheme::ConfigDir() + "/support.json";

        if(QFile::exists(userPath))
        {
            return userPath;
        }

        return QCoreApplication::applicationDirPath() + "/config/support.json";
    }

    QJsonObject ReadSupport()
    {
        QFile file(SupportFilePath());

        if(!file.open(QIODevice::ReadOnly))
        {
            return QJsonObject();
        }

        const QJsonDocument document = QJsonDocument::fromJson(file.readAll());

        return document.isObject() ? document.object() : QJsonObject();
    }

    QString SupportGithubUrl()
    {
        const QJsonObject support = ReadSupport();
        QString url = support.value("githubUrl").toString().trimmed();
        const QString repo = support.value("githubRepository").toString().trimmed();

        if(url.isEmpty() && repo.contains("/"))
        {
            url = "https://github.com/" + repo;
        }

        if(url.isEmpty())
        {
            url = QString("https://github.com/") + MASTERRGB_DEFAULT_REPO;
        }

        return url;
    }

    QString SupportReleasesUrl()
    {
        const QJsonObject support = ReadSupport();
        QString url = support.value("updatesUrl").toString().trimmed();

        if(url.isEmpty())
        {
            url = SupportGithubUrl() + "/releases";
        }

        return url;
    }

    void OpenWebUrl(const QString& value)
    {
        const QUrl url(value);

        if(url.isValid() && (url.scheme() == "https" || url.scheme() == "http"))
        {
            QDesktopServices::openUrl(url);
        }
    }

    QPushButton* MakeLinkButton(const QString& text, const QString& objectName, QWidget* parent)
    {
        QPushButton* button = new QPushButton(text, parent);
        button->setObjectName(objectName);
        button->setCursor(Qt::PointingHandCursor);
        button->setMinimumHeight(38);

        return button;
    }

    QLabel* MakeInfoLabel(const QString& text, const QString& objectName, QWidget* parent)
    {
        QLabel* label = new QLabel(text, parent);
        label->setObjectName(objectName);
        label->setWordWrap(true);
        label->setTextFormat(Qt::RichText);
        label->setOpenExternalLinks(true);
        label->setTextInteractionFlags(Qt::TextBrowserInteraction);

        return label;
    }

    QString VersionNotice(bool ok, const QString& latest, const QString& url, const QString& error, bool manual)
    {
        if(!ok)
        {
            return manual ? QString("Não foi possível verificar agora: %1").arg(error) : QString();
        }

        if(MasterRGBUpdate::Compare(latest, MASTERRGB_VERSION) > 0)
        {
            const QString page = url.isEmpty() ? SupportReleasesUrl() : url;

            return QString("<b>Versão %1 disponivel.</b> <a href=\"%2\">Baixar no GitHub</a>").arg(latest, page);
        }

        if(manual)
        {
            return QString("Você já está na versão mais recente (%1).").arg(MASTERRGB_VERSION);
        }

        return QString();
    }

    void ApplyUpdateNotice(QMainWindow* window, const QString& text)
    {
        QLabel* homeStatus    = window->findChild<QLabel*>("MasterRGBUpdateStatus");
        QLabel* supportStatus = window->findChild<QLabel*>("MasterRGBSupportUpdateStatus");

        for(QLabel* label : { homeStatus, supportStatus })
        {
            if(label == nullptr)
            {
                continue;
            }

            if(text.isEmpty())
            {
                label->clear();
                label->setVisible(false);
            }
            else
            {
                label->setText(text);
                label->setVisible(true);
            }
        }
    }

    void DownloadAndInstall(QMainWindow* window, const QString& installerUrl, const QString& version);

    void RunUpdateCheck(QMainWindow* window, bool manual)
    {
        if(window == nullptr)
        {
            return;
        }

        if(manual)
        {
            ApplyUpdateNotice(window, "Verificando atualizações...");
        }

        MasterRGBUpdate::Check(window, MASTERRGB_VERSION, [window, manual](bool ok, const QString& latest, const QString& url, const QString& installerUrl, const QString& error)
        {
            const QString notice = VersionNotice(ok, latest, url, error, manual);

            ApplyUpdateNotice(window, notice);

            if(!manual)
            {
                return;
            }

            QMessageBox box(window);
            box.setWindowTitle("Atualizações do MasterRGB");
            box.setIcon(ok ? QMessageBox::Information : QMessageBox::Warning);
            box.setText(ok ? QString("Versão publicada: %1\nVersão instalada: %2").arg(latest, MASTERRGB_VERSION)
                           : QString("Não foi possível consultar o GitHub.\n\n%1").arg(error));

            if(ok && MasterRGBUpdate::Compare(latest, MASTERRGB_VERSION) > 0)
            {
                box.setInformativeText("Deseja baixar e instalar a nova versão agora?");

                QPushButton* installBtn = box.addButton("Baixar e instalar", QMessageBox::ActionRole);
                QPushButton* pageBtn = box.addButton("Abrir página no GitHub", QMessageBox::ActionRole);
                box.addButton(QMessageBox::Close);

                box.exec();

                if(box.clickedButton() == installBtn)
                {
                    if(installerUrl.isEmpty())
                    {
                        ApplyUpdateNotice(window, "Não foi possível encontrar o instalador na release.");
                        OpenWebUrl(url.isEmpty() ? SupportReleasesUrl() : url);
                    }
                    else
                    {
                        DownloadAndInstall(window, installerUrl, latest);
                    }
                }
                else if(box.clickedButton() == pageBtn)
                {
                    OpenWebUrl(url.isEmpty() ? SupportReleasesUrl() : url);
                }
            }
            else
            {
                box.exec();
            }
        });
    }

    void DownloadAndInstall(QMainWindow* window, const QString& installerUrl, const QString& version)
    {
        QNetworkAccessManager* network = new QNetworkAccessManager(window);
        QNetworkRequest request{QUrl(installerUrl)};

        QString fileName = QString("MasterRGB-Setup-%1.exe").arg(version);
        QString tempPath = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
        QDir().mkpath(tempPath);
        QString filePath = tempPath + QDir::separator() + fileName;

        QFile* file = new QFile(filePath, window);
        if(!file->open(QIODevice::WriteOnly))
        {
            ApplyUpdateNotice(window, QString("Não foi possível salvar o instalador em %1.").arg(filePath));
            file->deleteLater();
            network->deleteLater();
            return;
        }

        ApplyUpdateNotice(window, "Baixando atualização...");

        QNetworkReply* reply = network->get(request);

        QObject::connect(reply, &QNetworkReply::readyRead, [file, reply]()
        {
            file->write(reply->readAll());
        });

        QObject::connect(reply, &QNetworkReply::finished, [reply, network, file, window, filePath]()
        {
            file->close();
            file->deleteLater();
            network->deleteLater();

            if(reply->error() != QNetworkReply::NoError)
            {
                ApplyUpdateNotice(window, QString("Falha ao baixar o instalador: %1.").arg(reply->errorString()));
                reply->deleteLater();
                return;
            }

            ApplyUpdateNotice(window, "Download concluído. Iniciando instalação...");
            QProcess::startDetached(filePath);
            reply->deleteLater();
        });
    }

    void BrandTabLabels(QMainWindow* window)
    {
        const QList<TabLabel*> labels = window->findChildren<TabLabel*>();

        for(TabLabel* tab : labels)
        {
            QLabel* name = tab->findChild<QLabel*>("name");

            if(name == nullptr)
            {
                continue;
            }

            const QString value = name->text();

            if(value.contains("About OpenRGB", Qt::CaseInsensitive) ||
               value.contains("Sobre o OpenRGB", Qt::CaseInsensitive))
            {
                name->setText("Sobre o MasterRGB");
            }
        }
    }

    QString DeviceCategory(const QString& deviceName)
    {
        const QString lower = deviceName.toLower();

        if(lower.contains("dram") || lower.contains("ram") || lower.contains("spectrix") ||
           lower.contains("memória") || lower.contains("memória"))
        {
            return "MEMÓRIA";
        }
        if(lower.contains("radeon") || lower.contains("geforce") || lower.contains("rtx") || lower.contains("red devil"))
        {
            return "PLACA DE VÍDEO";
        }
        if(lower.contains("msi") || lower.contains("motherboard") || lower.contains("placa-mae") || lower.contains("placa-mãe"))
        {
            return "PLACA-MÃE";
        }

        return "PERIFÉRICO";
    }

    QString DeviceTabName(QTabWidget* deviceTabs, int index)
    {
        QString deviceName = deviceTabs->tabText(index).trimmed();

        if(deviceName.isEmpty())
        {
            QWidget* button = deviceTabs->tabBar()->tabButton(index, QTabBar::LeftSide);

            if(button)
            {
                const QList<QLabel*> pieces = button->findChildren<QLabel*>();

                for(QLabel* piece : pieces)
                {
                    const QString part = piece->text().trimmed();

                    if(!part.isEmpty() && !part.startsWith("<img", Qt::CaseInsensitive))
                    {
                        deviceName += " " + part;
                    }
                }
            }
        }

        deviceName = deviceName.trimmed();

        if(deviceName.isEmpty())
        {
            deviceName = QString("Dispositivo %1").arg(index + 1);
        }

        return deviceName;
    }

    void PopulateHome(QMainWindow* window, QWidget* home, QTabWidget* mainTabs, QTabWidget* deviceTabs, QGridLayout* grid, QLabel* countLabel)
    {
        const int deviceCount = deviceTabs ? deviceTabs->count() : 0;

        if(deviceCount <= 0)
        {
            return;
        }

        while(QLayoutItem* item = grid->takeAt(0))
        {
            if(QWidget* widget = item->widget())
            {
                widget->deleteLater();
            }
            delete item;
        }

        countLabel->setText(QString("%1 dispositivo%2 detectado%2")
                            .arg(deviceCount)
                            .arg(deviceCount == 1 ? "" : "s"));

        QWidget* devicesPage = deviceTabs->parentWidget();

        for(int i = 0; i < deviceCount; i++)
        {
            const QString deviceName = DeviceTabName(deviceTabs, i);

            QFrame* card = new QFrame(home);
            card->setObjectName("MasterRGBDeviceCard");

            QVBoxLayout* cardLayout = new QVBoxLayout(card);
            cardLayout->setContentsMargins(14, 12, 14, 12);
            cardLayout->setSpacing(6);

            QLabel* categoryLabel = new QLabel(DeviceCategory(deviceName), card);
            categoryLabel->setObjectName("MasterRGBDeviceCategory");

            QLabel* nameLabel = new QLabel(deviceName, card);
            nameLabel->setObjectName("MasterRGBDeviceName");
            nameLabel->setWordWrap(true);

            QPushButton* openButton = new QPushButton("Ajustar", card);
            openButton->setObjectName("MasterRGBOpenDeviceButton");
            openButton->setCursor(Qt::PointingHandCursor);

            cardLayout->addWidget(categoryLabel);
            cardLayout->addWidget(nameLabel);
            cardLayout->addStretch(1);
            cardLayout->addWidget(openButton);

            grid->addWidget(card, i / 3, i % 3);

            QObject::connect(openButton, &QPushButton::clicked, card, [mainTabs, deviceTabs, devicesPage, i]()
            {
                if(deviceTabs && i < deviceTabs->count())
                {
                    deviceTabs->setCurrentIndex(i);
                }

                const int devicesIndex = mainTabs->indexOf(devicesPage);

                if(devicesIndex >= 0)
                {
                    mainTabs->setCurrentIndex(devicesIndex);
                }
            });
        }

        (void)window;
    }

    void RefreshProfileChoices(QMainWindow* window, QWidget* home)
    {
        QComboBox* source = window->findChild<QComboBox*>("ProfileBox");
        QComboBox* target = home->findChild<QComboBox*>("MasterRGBHomeProfile");
        QLabel* status    = home->findChild<QLabel*>("MasterRGBHomeProfileStatus");

        if(source == nullptr || target == nullptr)
        {
            return;
        }

        const QString previous = target->currentText();

        target->blockSignals(true);
        target->clear();

        for(int i = 0; i < source->count(); i++)
        {
            const QString name = source->itemText(i).trimmed();

            if(!name.isEmpty())
            {
                target->addItem(name);
            }
        }

        target->blockSignals(false);

        if(target->count() <= 0)
        {
            target->setEnabled(false);
            target->addItem("Nenhum perfil salvo");

            QPushButton* apply = home->findChild<QPushButton*>("MasterRGBHomeApply");

            if(apply)
            {
                apply->setEnabled(false);
            }

            if(status)
            {
                status->setText("Crie um perfil em <b>Salvar perfil</b>, na barra inferior. Depois ele aparece aqui e pode ser aplicado com um clique.");
            }

            return;
        }

        target->setEnabled(true);

        QPushButton* apply = home->findChild<QPushButton*>("MasterRGBHomeApply");

        if(apply)
        {
            apply->setEnabled(true);
        }

        QString selected = previous;
        if(selected.isEmpty())
        {
            selected = ReadLastProfileName();
        }

        const int index = target->findText(selected);

        if(index >= 0)
        {
            target->setCurrentIndex(index);
        }

        if(status && status->text().isEmpty())
        {
            status->setText("Aplicar um perfil grava as cores nos dispositivos. Depois disso, fechar o MasterRGB não apaga o efeito.");
        }
    }

    int FindMatchingModeIndex(RGBController* ctrl, const QStringList& keywords)
    {
        if(ctrl == nullptr)
        {
            return -1;
        }

        for(const QString& keyword : keywords)
        {
            for(unsigned int i = 0; i < ctrl->modes.size(); i++)
            {
                const QString modeName = QString::fromStdString(ctrl->modes[i].name).trimmed();
                if(modeName.compare(keyword, Qt::CaseInsensitive) == 0)
                {
                    return static_cast<int>(i);
                }
            }
        }

        for(const QString& keyword : keywords)
        {
            for(unsigned int i = 0; i < ctrl->modes.size(); i++)
            {
                const QString modeName = QString::fromStdString(ctrl->modes[i].name).trimmed();
                if(modeName.contains(keyword, Qt::CaseInsensitive))
                {
                    return static_cast<int>(i);
                }
            }
        }

        return -1;
    }

    QStringList EffectKeywords(const QString& effectKey)
    {
        if(effectKey == "static")
        {
            return { "Static", "Direct" };
        }
        if(effectKey == "cycle")
        {
            return { "Spectrum Cycle", "Color Cycle", "Spectrum", "Cycle" };
        }
        if(effectKey == "rainbow")
        {
            return { "Rainbow Wave", "Rainbow", "Wave" };
        }
        if(effectKey == "breathing")
        {
            return { "Breathing", "Breathe", "Pulse" };
        }
        if(effectKey == "flash")
        {
            return { "Flashing", "Flash", "Strobe", "Blink" };
        }
        if(effectKey == "off")
        {
            return { "Off" };
        }
        return { "Static", "Direct" };
    }

    void ApplyColorToControllerMode(RGBController* ctrl, int modeIdx, const QColor& color)
    {
        if(ctrl == nullptr || modeIdx < 0 || static_cast<size_t>(modeIdx) >= ctrl->modes.size())
        {
            return;
        }

        const RGBColor rgb = ToRGBColor(color.red(), color.green(), color.blue());
        ctrl->SetMode(modeIdx);

        mode& activeMode = ctrl->modes[modeIdx];
        const bool hasModeColor = (activeMode.flags & MODE_FLAG_HAS_MODE_SPECIFIC_COLOR) != 0;
        const bool hasPerLed    = (activeMode.flags & MODE_FLAG_HAS_PER_LED_COLOR) != 0;

        if(hasModeColor && (!hasPerLed || activeMode.color_mode == MODE_COLORS_MODE_SPECIFIC))
        {
            activeMode.color_mode = MODE_COLORS_MODE_SPECIFIC;
            const size_t minColors = std::max<size_t>(1, activeMode.colors_min);
            if(activeMode.colors.size() < minColors)
            {
                activeMode.colors.resize(minColors, rgb);
            }
            for(size_t i = 0; i < activeMode.colors.size(); i++)
            {
                activeMode.colors[i] = rgb;
            }
            ctrl->UpdateMode();
        }
        else if(hasPerLed)
        {
            activeMode.color_mode = MODE_COLORS_PER_LED;
            ctrl->UpdateMode();
            ctrl->SetAllLEDs(rgb);
            ctrl->UpdateLEDs();
        }
        else
        {
            ctrl->UpdateMode();
        }
    }

    QString ApplyGlobalEffect(const QString& effectKey, const QString& effectLabel, const QColor& color)
    {
        std::vector<RGBController*> controllers = ResourceManager::get()->GetRGBControllers();
        if(controllers.empty())
        {
            return "Nenhum dispositivo detectado para aplicar o efeito.";
        }

        const QStringList keywords = EffectKeywords(effectKey);
        int applied = 0;
        int skipped = 0;

        for(RGBController* ctrl : controllers)
        {
            if(ctrl == nullptr)
            {
                continue;
            }

            int modeIdx = FindMatchingModeIndex(ctrl, keywords);
            QColor applyColor = color;

            if(modeIdx < 0 && effectKey == "off")
            {
                modeIdx = FindMatchingModeIndex(ctrl, { "Static", "Direct" });
                applyColor = QColor(0, 0, 0);
            }

            if(modeIdx >= 0)
            {
                ApplyColorToControllerMode(ctrl, modeIdx, (effectKey == "off") ? QColor(0, 0, 0) : applyColor);
                applied++;
            }
            else if(effectKey == "off")
            {
                ctrl->SetAllLEDs(0);
                ctrl->UpdateLEDs();
                applied++;
            }
            else
            {
                skipped++;
            }
        }

        if(applied == 0)
        {
            return QString("Nenhum dispositivo suporta o efeito <b>%1</b>.").arg(effectLabel.toHtmlEscaped());
        }

        if(skipped > 0)
        {
            return QString("Efeito <b>%1</b> aplicado em %2 dispositivo(s) (%3 sem suporte a esse modo).")
                .arg(effectLabel.toHtmlEscaped())
                .arg(applied)
                .arg(skipped);
        }

        return QString("Efeito <b>%1</b> aplicado em %2 dispositivo(s).")
            .arg(effectLabel.toHtmlEscaped())
            .arg(applied);
    }

    void UpdateColorPreview(QLabel* swatch, QLabel* hexLabel, const QColor& color)
    {
        if(swatch)
        {
            swatch->setStyleSheet(QString("background-color: %1; border: 2px solid #927AFF; border-radius: 8px;").arg(color.name()));
        }
        if(hexLabel)
        {
            hexLabel->setText(color.name().toUpper());
        }
    }

    QWidget* CreateHomePage(QMainWindow* window, QTabWidget* mainTabs, QTabWidget* deviceTabs)
    {
        QWidget* page = new QWidget(mainTabs);
        page->setObjectName("MasterRGBHomePage");

        QVBoxLayout* pageLayout = new QVBoxLayout(page);
        pageLayout->setContentsMargins(0, 0, 0, 0);

        QScrollArea* scroll = new QScrollArea(page);
        scroll->setObjectName("MasterRGBHomeScroll");
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setStyleSheet("QScrollArea#MasterRGBHomeScroll { background: transparent; border: none; } QWidget#MasterRGBHomeContainer { background: transparent; }");

        QWidget* home = new QWidget(scroll);
        home->setObjectName("MasterRGBHomeContainer");

        QVBoxLayout* layout = new QVBoxLayout(home);
        layout->setContentsMargins(28, 22, 28, 22);
        layout->setSpacing(14);

        QLabel* title = new QLabel("Início", home);
        title->setObjectName("MasterRGBHomeTitle");

        QLabel* description = new QLabel(
            "Controle rápido para todos os dispositivos. Escolha um efeito pré-programado e a cor "
            "ao lado, ou abra a aba Dispositivos para personalizar cada componente.", home);
        description->setObjectName("MasterRGBHomeDescription");
        description->setWordWrap(true);

        layout->addWidget(title);
        layout->addWidget(description);

        /*-------------------------------------------------*\
        | Top split: pre-programmed effects on the left,    |
        | color picker & quick swatches on the right.       |
        \*-------------------------------------------------*/
        QHBoxLayout* controlsSplit = new QHBoxLayout();
        controlsSplit->setSpacing(14);

        QFrame* effectsPanel = new QFrame(home);
        effectsPanel->setObjectName("MasterRGBPanel");
        QVBoxLayout* effectsLayout = new QVBoxLayout(effectsPanel);
        effectsLayout->setContentsMargins(18, 16, 18, 16);
        effectsLayout->setSpacing(10);

        QLabel* effectsTitle = new QLabel("Efeitos pré-programados", effectsPanel);
        effectsTitle->setObjectName("MasterRGBPanelTitle");

        QLabel* effectsHint = new QLabel(
            "Aplica o efeito escolhido em todos os dispositivos compatíveis.", effectsPanel);
        effectsHint->setObjectName("MasterRGBPanelHint");
        effectsHint->setWordWrap(true);

        QGridLayout* effectGrid = new QGridLayout();
        effectGrid->setHorizontalSpacing(10);
        effectGrid->setVerticalSpacing(10);

        struct EffectDef { const char* key; const char* label; };
        const EffectDef effectDefs[] = {
            { "static",    "Estático" },
            { "cycle",     "Ciclo de cores" },
            { "rainbow",   "Arco-íris" },
            { "breathing", "Respiração" },
            { "flash",     "Flash" },
            { "off",       "Desligar LEDs" }
        };

        QButtonGroup* effectGroup = new QButtonGroup(effectsPanel);
        effectGroup->setExclusive(true);

        QLabel* effectStatus = new QLabel(effectsPanel);
        effectStatus->setObjectName("MasterRGBHomeEffectStatus");
        effectStatus->setWordWrap(true);

        QColor* selectedColor = new QColor(0x70, 0x48, 0xE8);
        QString* selectedEffectKey = new QString("static");
        QString* selectedEffectLabel = new QString("Estático");

        for(int i = 0; i < 6; i++)
        {
            QPushButton* btn = new QPushButton(effectDefs[i].label, effectsPanel);
            btn->setObjectName("MasterRGBEffectButton");
            btn->setCheckable(true);
            btn->setCursor(Qt::PointingHandCursor);
            btn->setMinimumHeight(38);
            if(i == 0)
            {
                btn->setChecked(true);
            }
            effectGroup->addButton(btn, i);
            effectGrid->addWidget(btn, i / 2, i % 2);

            const QString key = QString::fromUtf8(effectDefs[i].key);
            const QString label = QString::fromUtf8(effectDefs[i].label);

            QObject::connect(btn, &QPushButton::clicked, effectsPanel, [key, label, selectedColor, selectedEffectKey, selectedEffectLabel, effectStatus]()
            {
                *selectedEffectKey = key;
                *selectedEffectLabel = label;
                effectStatus->setText(ApplyGlobalEffect(key, label, *selectedColor));
            });
        }

        effectsLayout->addWidget(effectsTitle);
        effectsLayout->addWidget(effectsHint);
        effectsLayout->addLayout(effectGrid);
        effectsLayout->addStretch(1);
        effectsLayout->addWidget(effectStatus);

        /*-------------------------------------------------*\
        | Right panel: color selector + preset swatches.    |
        \*-------------------------------------------------*/
        QFrame* colorPanel = new QFrame(home);
        colorPanel->setObjectName("MasterRGBPanel");
        QVBoxLayout* colorLayout = new QVBoxLayout(colorPanel);
        colorLayout->setContentsMargins(18, 16, 18, 16);
        colorLayout->setSpacing(10);

        QLabel* colorTitle = new QLabel("Cor principal", colorPanel);
        colorTitle->setObjectName("MasterRGBPanelTitle");

        QLabel* colorHint = new QLabel(
            "Escolha uma cor rápida ou abra o seletor completo.", colorPanel);
        colorHint->setObjectName("MasterRGBPanelHint");
        colorHint->setWordWrap(true);

        QHBoxLayout* previewRow = new QHBoxLayout();
        previewRow->setSpacing(10);

        QLabel* colorSwatch = new QLabel(colorPanel);
        colorSwatch->setObjectName("MasterRGBColorSwatch");
        colorSwatch->setFixedSize(42, 42);

        QLabel* colorHex = new QLabel(colorPanel);
        colorHex->setObjectName("MasterRGBColorHex");

        QPushButton* pickColorBtn = new QPushButton("Escolher cor...", colorPanel);
        pickColorBtn->setObjectName("MasterRGBPickColorButton");
        pickColorBtn->setCursor(Qt::PointingHandCursor);
        pickColorBtn->setMinimumHeight(34);

        previewRow->addWidget(colorSwatch);
        previewRow->addWidget(colorHex);
        previewRow->addStretch(1);
        previewRow->addWidget(pickColorBtn);

        UpdateColorPreview(colorSwatch, colorHex, *selectedColor);

        QHBoxLayout* swatchRow = new QHBoxLayout();
        swatchRow->setSpacing(8);
        const QList<QColor> presets = {
            QColor("#FFFFFF"), QColor("#FF3B30"), QColor("#FF9500"),
            QColor("#FFCC00"), QColor("#34C759"), QColor("#00C7BE"),
            QColor("#007AFF"), QColor("#7048E8"), QColor("#FF2D55")
        };

        for(const QColor& preset : presets)
        {
            QPushButton* sw = new QPushButton(colorPanel);
            sw->setFixedSize(26, 26);
            sw->setCursor(Qt::PointingHandCursor);
            sw->setToolTip(preset.name().toUpper());
            sw->setStyleSheet(QString("QPushButton { background-color: %1; border: 1px solid #4A5568; border-radius: 6px; } QPushButton:hover { border: 2px solid #FFFFFF; }").arg(preset.name()));
            swatchRow->addWidget(sw);

            QObject::connect(sw, &QPushButton::clicked, colorPanel, [preset, colorSwatch, colorHex, selectedColor, selectedEffectKey, selectedEffectLabel, effectStatus]()
            {
                *selectedColor = preset;
                UpdateColorPreview(colorSwatch, colorHex, preset);
                effectStatus->setText(ApplyGlobalEffect(*selectedEffectKey, *selectedEffectLabel, preset));
            });
        }
        swatchRow->addStretch(1);

        QPushButton* applyAllBtn = new QPushButton("Aplicar em todos os dispositivos", colorPanel);
        applyAllBtn->setObjectName("MasterRGBHomeApplyAll");
        applyAllBtn->setCursor(Qt::PointingHandCursor);
        applyAllBtn->setMinimumHeight(36);

        QObject::connect(pickColorBtn, &QPushButton::clicked, colorPanel, [window, colorSwatch, colorHex, selectedColor, selectedEffectKey, selectedEffectLabel, effectStatus]()
        {
            const QColor chosen = QColorDialog::getColor(*selectedColor, window, "Escolher cor dos dispositivos");
            if(!chosen.isValid())
            {
                return;
            }
            *selectedColor = chosen;
            UpdateColorPreview(colorSwatch, colorHex, chosen);
            effectStatus->setText(ApplyGlobalEffect(*selectedEffectKey, *selectedEffectLabel, chosen));
        });

        QObject::connect(applyAllBtn, &QPushButton::clicked, colorPanel, [selectedColor, selectedEffectKey, selectedEffectLabel, effectStatus]()
        {
            effectStatus->setText(ApplyGlobalEffect(*selectedEffectKey, *selectedEffectLabel, *selectedColor));
        });

        colorLayout->addWidget(colorTitle);
        colorLayout->addWidget(colorHint);
        colorLayout->addLayout(previewRow);
        colorLayout->addLayout(swatchRow);
        colorLayout->addStretch(1);
        colorLayout->addWidget(applyAllBtn);

        controlsSplit->addWidget(effectsPanel, 3);
        controlsSplit->addWidget(colorPanel, 2);
        layout->addLayout(controlsSplit);

        /*-------------------------------------------------*\
        | Profile panel: quick apply of saved profiles.     |
        \*-------------------------------------------------*/
        QFrame* profilePanel = new QFrame(home);
        profilePanel->setObjectName("MasterRGBPanel");

        QVBoxLayout* profileLayout = new QVBoxLayout(profilePanel);
        profileLayout->setContentsMargins(18, 14, 18, 14);
        profileLayout->setSpacing(8);

        QLabel* profileTitle = new QLabel("Perfis salvos", profilePanel);
        profileTitle->setObjectName("MasterRGBPanelTitle");

        QHBoxLayout* profileRow = new QHBoxLayout();
        profileRow->setSpacing(10);

        QComboBox* profileCombo = new QComboBox(profilePanel);
        profileCombo->setObjectName("MasterRGBHomeProfile");
        profileCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        profileCombo->setMinimumHeight(34);

        QPushButton* applyButton = new QPushButton("Aplicar perfil", profilePanel);
        applyButton->setObjectName("MasterRGBHomeApply");
        applyButton->setCursor(Qt::PointingHandCursor);
        applyButton->setMinimumHeight(34);
        applyButton->setMinimumWidth(150);

        profileRow->addWidget(profileCombo, 1);
        profileRow->addWidget(applyButton);

        QLabel* profileStatus = new QLabel(profilePanel);
        profileStatus->setObjectName("MasterRGBHomeProfileStatus");
        profileStatus->setWordWrap(true);

        profileLayout->addWidget(profileTitle);
        profileLayout->addLayout(profileRow);
        profileLayout->addWidget(profileStatus);

        layout->addWidget(profilePanel);

        QObject::connect(applyButton, &QPushButton::clicked, home, [window, profileCombo, profileStatus]()
        {
            QComboBox* source = window->findChild<QComboBox*>("ProfileBox");
            QPushButton* load = window->findChild<QPushButton*>("ButtonLoadProfile");
            const QString name = profileCombo->currentText().trimmed();

            if(source == nullptr || load == nullptr || name.isEmpty() || profileCombo->count() <= 0)
            {
                return;
            }

            const int index = source->findText(name);

            if(index < 0)
            {
                profileStatus->setText("Esse perfil não está mais na lista. Salve-o novamente.");
                return;
            }

            source->setCurrentIndex(index);
            QMetaObject::invokeMethod(load, "click", Qt::QueuedConnection);
            SaveLastProfileName(name);

            profileStatus->setText(QString("Perfil <b>%1</b> enviado ao motor RGB.").arg(name.toHtmlEscaped()));
        });

        QObject::connect(profileCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), home, [profileStatus](int)
        {
            profileStatus->clear();
        });

        QLabel* updateStatus = MakeInfoLabel(QString(), "MasterRGBUpdateStatus", home);
        updateStatus->setVisible(false);
        layout->addWidget(updateStatus);

        layout->addStretch(1);

        RefreshProfileChoices(window, home);

        /*-------------------------------------------------*\
        | Profiles load after the dialog is built, so the   |
        | list is refreshed whenever the page is shown.     |
        \*-------------------------------------------------*/
        QObject::connect(mainTabs, &QTabWidget::currentChanged, home, [window, home, page, mainTabs](int index)
        {
            if(mainTabs->widget(index) == page)
            {
                RefreshProfileChoices(window, home);
            }
        });

        QTimer* profileTimer = new QTimer(home);
        profileTimer->setInterval(2000);

        QObject::connect(profileTimer, &QTimer::timeout, home, [=]()
        {
            QComboBox* source = window->findChild<QComboBox*>("ProfileBox");

            if(source && source->count() > 0)
            {
                profileTimer->stop();
            }

            RefreshProfileChoices(window, home);
        });

        profileTimer->start();

        scroll->setWidget(home);
        pageLayout->addWidget(scroll);

        return page;
    }

    QWidget* CreateSupportPage(QTabWidget* mainTabs)
    {
        QWidget* page = new QWidget(mainTabs);
        page->setObjectName("MasterRGBSupportPage");

        QVBoxLayout* pageLayout = new QVBoxLayout(page);
        pageLayout->setContentsMargins(0, 0, 0, 0);

        QScrollArea* scroll = new QScrollArea(page);
        scroll->setObjectName("MasterRGBSupportScroll");
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setStyleSheet("QScrollArea#MasterRGBSupportScroll { background: transparent; border: none; } QWidget#MasterRGBSupportContainer { background: transparent; }");

        QWidget* container = new QWidget(scroll);
        container->setObjectName("MasterRGBSupportContainer");

        QVBoxLayout* layout = new QVBoxLayout(container);
        layout->setContentsMargins(28, 22, 28, 22);
        layout->setSpacing(16);

        /*-------------------------------------------------*\
        | 1. Apoie o MasterRGB                              |
        \*-------------------------------------------------*/
        QLabel* title = new QLabel("Apoie o MasterRGB", container);
        title->setObjectName("MasterRGBSupportTitle");

        QLabel* description = new QLabel(
            "O MasterRGB e gratuito e de código aberto. Se ele ajuda no seu setup, você pode apoiar "
            "o projeto com uma doacao voluntária ou acompanhar as novidades no GitHub. Nada e "
            "cobrado e nada e enviado automaticamente pelo aplicativo.", container);
        description->setObjectName("MasterRGBSupportDescription");
        description->setWordWrap(true);

        layout->addWidget(title);
        layout->addWidget(description);

        const QJsonObject support = ReadSupport();
        const QString paypal = support.value("paypalUrl").toString().trimmed();

        if(!paypal.isEmpty() && QUrl(paypal).isValid())
        {
            QHBoxLayout* donateRow = new QHBoxLayout();
            donateRow->setSpacing(16);

            QLabel* qrLabel = new QLabel(container);
            qrLabel->setObjectName("MasterRGBPayPalQr");
            qrLabel->setFixedSize(148, 148);
            qrLabel->setAlignment(Qt::AlignCenter);

            const QString qrPath = QCoreApplication::applicationDirPath() + "/assets/paypal-qr.png";
            const QPixmap qr(qrPath);

            if(!qr.isNull())
            {
                qrLabel->setPixmap(qr.scaled(144, 144, Qt::KeepAspectRatio, Qt::SmoothTransformation));
            }
            else
            {
                qrLabel->setText("QR indisponivel");
            }

            QVBoxLayout* donateColumn = new QVBoxLayout();
            donateColumn->setSpacing(8);

            QLabel* donateText = new QLabel(
                "Aponte a camera do celular para o código ou use o botao, e escolha qualquer valor.", container);
            donateText->setObjectName("MasterRGBSupportText");
            donateText->setWordWrap(true);

            QPushButton* donate = MakeLinkButton("Apoiar via PayPal", "MasterRGBDonateButton", container);
            donate->setMaximumWidth(240);

            QObject::connect(donate, &QPushButton::clicked, container, [paypal]()
            {
                OpenWebUrl(paypal);
            });

            donateColumn->addWidget(donateText);
            donateColumn->addWidget(donate);
            donateColumn->addStretch(1);

            donateRow->addWidget(qrLabel);
            donateRow->addLayout(donateColumn, 1);

            layout->addLayout(donateRow);
        }

        /*-------------------------------------------------*\
        | 2. Sobre o MasterRGB                              |
        \*-------------------------------------------------*/
        QFrame* infoPanel = new QFrame(container);
        infoPanel->setObjectName("MasterRGBPanel");

        QVBoxLayout* infoLayout = new QVBoxLayout(infoPanel);
        infoLayout->setContentsMargins(18, 16, 18, 16);
        infoLayout->setSpacing(12);

        QLabel* infoTitle = new QLabel("Sobre o MasterRGB", infoPanel);
        infoTitle->setObjectName("MasterRGBPanelTitle");

        QLabel* infoSubtitle = new QLabel("Controle de iluminação RGB para Windows", infoPanel);
        infoSubtitle->setObjectName("MasterRGBPanelHint");

        infoLayout->addWidget(infoTitle);
        infoLayout->addWidget(infoSubtitle);

        QGridLayout* detailsGrid = new QGridLayout();
        detailsGrid->setContentsMargins(0, 4, 0, 4);
        detailsGrid->setHorizontalSpacing(20);
        detailsGrid->setVerticalSpacing(8);

        auto addRow = [&](int row, const QString& labelText, const QString& valueHtml)
        {
            QLabel* lbl = new QLabel(labelText, infoPanel);
            lbl->setObjectName("MasterRGBInfoKey");

            QLabel* val = new QLabel(valueHtml, infoPanel);
            val->setObjectName("MasterRGBInfoVal");
            val->setTextFormat(Qt::RichText);
            val->setOpenExternalLinks(true);
            val->setTextInteractionFlags(Qt::TextBrowserInteraction);

            detailsGrid->addWidget(lbl, row, 0, Qt::AlignTop | Qt::AlignLeft);
            detailsGrid->addWidget(val, row, 1, Qt::AlignTop | Qt::AlignLeft);
        };

        int r = 0;
        addRow(r++, "Versão:", QString("<b>MasterRGB %1</b> (base %2)").arg(MASTERRGB_VERSION, MASTERRGB_BASE));
        addRow(r++, "Versão do Qt:", QT_VERSION_STR);
        addRow(r++, "Versão do SO:", QSysInfo::prettyProductName());
        addRow(r++, "Licença:", "Licença Pública Geral GNU, versão 2 (GPL-2.0)");
        addRow(r++, "Direitos autorais:", "Adam Honse (base OpenRGB) e projeto MasterRGB");
        addRow(r++, "GitHub:", QString("<a href=\"%1\">%1</a>").arg(SupportGithubUrl()));

        detailsGrid->setColumnStretch(1, 1);
        infoLayout->addLayout(detailsGrid);

        QHBoxLayout* buttonRow = new QHBoxLayout();
        buttonRow->setSpacing(12);

        QPushButton* updates = MakeLinkButton("Verificar atualizações", "MasterRGBUpdatesButton", infoPanel);
        updates->setMaximumWidth(220);
        QObject::connect(updates, &QPushButton::clicked, infoPanel, [page]()
        {
            QMainWindow* window = qobject_cast<QMainWindow*>(page->window());
            RunUpdateCheck(window, true);
        });

        QPushButton* githubButton = MakeLinkButton("Abrir no GitHub", "MasterRGBGithubButton", infoPanel);
        githubButton->setMaximumWidth(220);
        QObject::connect(githubButton, &QPushButton::clicked, infoPanel, []()
        {
            OpenWebUrl(SupportGithubUrl());
        });

        buttonRow->addWidget(updates);
        buttonRow->addWidget(githubButton);
        buttonRow->addStretch(1);

        infoLayout->addSpacing(4);
        infoLayout->addLayout(buttonRow);

        QLabel* updateStatus = MakeInfoLabel(QString(), "MasterRGBSupportUpdateStatus", infoPanel);
        updateStatus->setVisible(false);
        infoLayout->addWidget(updateStatus);

        QLabel* note = new QLabel(
            "Atualizações são publicadas na pagina de Releases. O aplicativo avisa quando existe "
            "versão nova, mas so baixa e instala com a sua confirmacao.", infoPanel);
        note->setObjectName("MasterRGBSupportNote");
        note->setWordWrap(true);
        infoLayout->addWidget(note);

        layout->addWidget(infoPanel);
        layout->addStretch(1);

        scroll->setWidget(container);
        pageLayout->addWidget(scroll);

        return page;
    }

    void AddHomePage(QMainWindow* window, QTabWidget* mainTabs, QTabWidget* deviceTabs)
    {
        if(mainTabs->findChild<QWidget*>("MasterRGBHomePage") != nullptr)
        {
            return;
        }

        QWidget* home = CreateHomePage(window, mainTabs, deviceTabs);
        const int index = mainTabs->insertTab(0, home, "");

        TabLabel* label = new TabLabel(OpenRGBFont::bulb, "Início", (char*)"Início", (char*)"MasterRGB");
        mainTabs->tabBar()->setTabButton(index, QTabBar::LeftSide, label);

        /*-------------------------------------------------*\
        | Open with the panel visible. The dialog restores  |
        | the last device tab while it builds, so the final |
        | attach puts the dashboard in front.               |
        \*-------------------------------------------------*/
        mainTabs->setCurrentIndex(index);
    }

    void AddSupportPage(QTabWidget* mainTabs)
    {
        if(mainTabs->findChild<QWidget*>("MasterRGBSupportPage") != nullptr)
        {
            return;
        }

        QWidget* page = CreateSupportPage(mainTabs);
        const int index = mainTabs->addTab(page, "");

        TabLabel* label = new TabLabel(OpenRGBFont::toolbox, "Apoiar", (char*)"Apoiar", (char*)"MasterRGB");
        mainTabs->tabBar()->setTabButton(index, QTabBar::LeftSide, label);
    }

    void RemoveInformationTab(QMainWindow* window, QTabWidget* mainTabs)
    {
        QWidget* tabInfo = window->findChild<QWidget*>("TabInformation");

        if(tabInfo != nullptr)
        {
            const int infoIdx = mainTabs->indexOf(tabInfo);

            if(infoIdx >= 0)
            {
                mainTabs->removeTab(infoIdx);
            }
            tabInfo->setVisible(false);
            tabInfo->hide();
        }

        for(int i = mainTabs->count() - 1; i >= 0; --i)
        {
            QWidget* page = mainTabs->widget(i);
            const QString tabText = mainTabs->tabText(i);

            if(page != nullptr && (page->objectName() == "TabInformation" ||
               tabText.contains("Information", Qt::CaseInsensitive) ||
               tabText.contains("Informações", Qt::CaseInsensitive)))
            {
                mainTabs->removeTab(i);
                page->setVisible(false);
                page->hide();
            }
        }
    }

    void SyncThemeCombo(QMainWindow* window)
    {
        QComboBox* combo = window->findChild<QComboBox*>("ComboBoxTheme");

        if(combo == nullptr)
        {
            return;
        }

        const QString current = MasterRGBTheme::Current();

        combo->blockSignals(true);
        combo->setCurrentText(current);
        combo->blockSignals(false);
        combo->setToolTip("Tema aplicado imediatamente: Auto, Claro ou Escuro.");
    }

    void RestoreStartupProfile(QMainWindow* window)
    {
        if(window->property("mrgbStartupProfileStarted").toBool())
        {
            return;
        }

        window->setProperty("mrgbStartupProfileStarted", true);

        QTimer* timer = new QTimer(window);
        timer->setInterval(500);
        timer->setProperty("tries", 0);

        QObject::connect(timer, &QTimer::timeout, window, [window, timer]()
        {
            const int tries = timer->property("tries").toInt() + 1;
            timer->setProperty("tries", tries);

            const QString profile = ReadLastProfileName();

            if(profile.isEmpty() || tries > 120)
            {
                timer->stop();
                return;
            }

            QComboBox* box = window->findChild<QComboBox*>("ProfileBox");
            QPushButton* loadButton = window->findChild<QPushButton*>("ButtonLoadProfile");
            QProgressBar* progressBar = window->findChild<QProgressBar*>("DetectionProgressBar");
            QTabWidget* deviceTabs = window->findChild<QTabWidget*>("DevicesTabBar");

            if(box == nullptr || loadButton == nullptr)
            {
                return;
            }

            const int index = box->findText(profile);

            if(index < 0)
            {
                return;
            }

            /*-------------------------------------------------*\
            | Wait until hardware device detection completes:   |
            | 1. Progress bar is hidden (SetDetectionViewState) |
            | 2. ButtonLoadProfile is visible/unhidden          |
            | 3. ResourceManager reports 100% detection         |
            | 4. Device tabs are populated                      |
            \*-------------------------------------------------*/
            const bool progressHidden = (progressBar == nullptr || progressBar->isHidden());
            const bool buttonReady = !loadButton->isHidden();
            const bool percentDone = (ResourceManager::get()->GetDetectionPercent() >= 100);
            const bool hasDevices = (deviceTabs != nullptr && deviceTabs->count() > 0);

            const bool detectionFinished = percentDone && progressHidden && buttonReady && (hasDevices || tries >= 40);

            if(!detectionFinished)
            {
                return;
            }

            timer->stop();
            box->setCurrentIndex(index);
            QMetaObject::invokeMethod(loadButton, "click", Qt::QueuedConnection);

            QComboBox* homeProfile = window->findChild<QComboBox*>("MasterRGBHomeProfile");
            QLabel* homeStatus    = window->findChild<QLabel*>("MasterRGBHomeProfileStatus");

            if(homeProfile)
            {
                const int homeIdx = homeProfile->findText(profile);
                if(homeIdx >= 0)
                {
                    homeProfile->blockSignals(true);
                    homeProfile->setCurrentIndex(homeIdx);
                    homeProfile->blockSignals(false);
                }
            }

            if(homeStatus)
            {
                homeStatus->setText(QString("Perfil <b>%1</b> restaurado na inicialização.").arg(profile.toHtmlEscaped()));
            }
        });

        timer->start();
    }
}

void MasterRGBUi::Attach(QMainWindow* window)
{
    if(window == nullptr)
    {
        return;
    }

    QCoreApplication::setOrganizationName("MasterRGB");
    QCoreApplication::setApplicationName("MasterRGB");

    MasterRGBTheme::ApplySaved();

    const QString version = "MasterRGB " MASTERRGB_VERSION;
    window->setWindowTitle(version);

    const QString iconPath = QCoreApplication::applicationDirPath() + "/assets/MasterRGB-icon.png";

    if(QFile::exists(iconPath))
    {
        const QIcon icon(iconPath);
        window->setWindowIcon(icon);

        if(qApp->windowIcon().isNull())
        {
            qApp->setWindowIcon(icon);
        }
    }

    auto attachPages = [window]()
    {
        window->setWindowTitle("MasterRGB " MASTERRGB_VERSION);

        if(QFile::exists(QCoreApplication::applicationDirPath() + "/assets/MasterRGB-icon.png"))
        {
            window->setWindowIcon(QIcon(QCoreApplication::applicationDirPath() + "/assets/MasterRGB-icon.png"));
        }

        const QList<QSystemTrayIcon*> trayIcons = window->findChildren<QSystemTrayIcon*>();

        for(QSystemTrayIcon* tray : trayIcons)
        {
            tray->setToolTip("MasterRGB");

            if(QFile::exists(QCoreApplication::applicationDirPath() + "/assets/MasterRGB-icon.png"))
            {
                tray->setIcon(QIcon(QCoreApplication::applicationDirPath() + "/assets/MasterRGB-icon.png"));
            }
        }

        BrandTabLabels(window);

        QTabWidget* mainTabs = window->findChild<QTabWidget*>("MainTabBar");

        if(mainTabs == nullptr)
        {
            return;
        }

        QTabWidget* deviceTabs = window->findChild<QTabWidget*>("DevicesTabBar");

        RemoveInformationTab(window, mainTabs);
        AddHomePage(window, mainTabs, deviceTabs);
        AddSupportPage(mainTabs);
        SyncThemeCombo(window);
        RestoreStartupProfile(window);

        MasterRGBTheme::ApplySaved();
    };

    QTimer::singleShot(0, window, attachPages);
    QTimer::singleShot(900, window, attachPages);

    /*-----------------------------------------------------*\
    | Silent update check once the window is ready. Missing  |
    | network or no release yet stays invisible.            |
    \*-----------------------------------------------------*/
    QTimer::singleShot(5000, window, [window]()
    {
        RunUpdateCheck(window, false);
    });
}
