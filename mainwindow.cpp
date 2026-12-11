#include "mainwindow.h"
#include "ui_mainwindow.h"
#include "huffman.h"
#include <QFileDialog>
#include <QMessageBox>
#include <QFileInfo>
#include <QDir>
#include <QProcess>

QString formatSize(qint64 bytes) {
    if (bytes < 1024) return QString::number(bytes) + " bytes";
    if (bytes < 1024LL * 1024) return QString::number(bytes / 1024.0, 'f', 2) + " KB";
    if (bytes < 1024LL * 1024 * 1024) return QString::number(bytes / (1024.0 * 1024), 'f', 2) + " MB";
    return QString::number(bytes / (1024.0 * 1024 * 1024), 'f', 2) + " GB";
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent), ui(new Ui::MainWindow), gsProcess(new QProcess(this)) 
{
    ui->setupUi(this);
    
    ui->pdfPresetCombo->addItems({
        "Screen (Smallest, Low Quality)",
        "Ebook (Balanced Size/Quality)",
        "Printer (High Quality)",
        "Prepress (Maximum Quality, Largest)"
    });

    // GENERAL FILE SECTION (Preserved exact Huffman functionality)
    connect(ui->browseButton, &QPushButton::clicked, this, [this]() {
        QString fileName = QFileDialog::getOpenFileName(this, "Select a File", "", "All Files (*.*)");
        if (!fileName.isEmpty()) ui->filePathEdit->setText(fileName);
    });

    connect(ui->compressButton, &QPushButton::clicked, this, [this]() {
        QString inputPath = ui->filePathEdit->text().trimmed();
        if (inputPath.isEmpty()) return;
        QFileInfo inputInfo(inputPath);
        if (!inputInfo.exists() || inputInfo.size() == 0) {
            QMessageBox::warning(this, "Error", "Invalid or empty file.");
            return;
        }

        QString outputPath = QFileDialog::getSaveFileName(this, "Save Archive", inputPath + ".huff", "Huffman Archive (*.huff)");
        if (outputPath.isEmpty() || inputInfo.absoluteFilePath() == QFileInfo(outputPath).absoluteFilePath()) return;

        ui->statusLabel->setText("Compressing via Huffman...");
        string errorMsg;
        if (compressFile(inputPath.toStdString(), outputPath.toStdString(), errorMsg)) {
            qint64 ogSize = inputInfo.size(), newSize = QFileInfo(outputPath).size();
            ui->originalSizeLabel->setText("Original: " + formatSize(ogSize));
            ui->compressedSizeLabel->setText("Archive: " + formatSize(newSize));
            ui->ratioLabel->setText("Ratio: " + QString::number(newSize * 100.0 / ogSize, 'f', 1) + "%");
            ui->statusLabel->setText("Huffman compression successful.");
            ui->progressBar->setValue(100);
        } else {
            QMessageBox::critical(this, "Error", QString::fromStdString(errorMsg));
        }
    });

    connect(ui->decompressButton, &QPushButton::clicked, this, [this]() {
        QString inputPath = ui->filePathEdit->text().trimmed();
        if (inputPath.isEmpty()) return;
        QString defaultOut = inputPath.endsWith(".huff", Qt::CaseInsensitive) ? inputPath.left(inputPath.length() - 5) : inputPath + ".restored";
        QString outputPath = QFileDialog::getSaveFileName(this, "Save Restored File", defaultOut, "All Files (*.*)");
        if (outputPath.isEmpty()) return;

        ui->statusLabel->setText("Decompressing...");
        string errorMsg;
        if (decompressFile(inputPath.toStdString(), outputPath.toStdString(), errorMsg)) {
            ui->statusLabel->setText("Decompression successful.");
            ui->progressBar->setValue(100);
        } else {
            QMessageBox::critical(this, "Error", QString::fromStdString(errorMsg));
        }
    });

    // PDF OPTIMIZATION SECTION (Ghostscript)
    connect(ui->browseGsButton, &QPushButton::clicked, this, [this]() {
        QString gsPath = QFileDialog::getOpenFileName(this, "Locate Ghostscript Executable", "C:/Program Files/gs", "Executables (*.exe)");
        if (!gsPath.isEmpty()) ui->gsPathEdit->setText(QDir::toNativeSeparators(gsPath));
    });

    connect(ui->browsePdfButton, &QPushButton::clicked, this, [this]() {
        QString fileName = QFileDialog::getOpenFileName(this, "Select a PDF File", "", "PDF Files (*.pdf)");
        if (!fileName.isEmpty()) ui->pdfFilePathEdit->setText(fileName);
    });

    connect(ui->pdfOptimizeButton, &QPushButton::clicked, this, [this]() {
        QString inputPath = ui->pdfFilePathEdit->text().trimmed();
        QString gsExe = ui->gsPathEdit->text().trimmed();

        if (inputPath.isEmpty() || gsExe.isEmpty()) {
            QMessageBox::warning(this, "PDF Optimizer", "Please provide both the PDF file and the Ghostscript path.");
            return;
        }

        QFileInfo inputInfo(inputPath);
        if (!inputInfo.exists() || inputInfo.suffix().toLower() != "pdf") {
            QMessageBox::warning(this, "PDF Optimizer", "Invalid PDF file selected.");
            return;
        }

        QString outputPath = QFileDialog::getSaveFileName(this, "Save Optimized PDF", 
            inputInfo.absolutePath() + "/" + inputInfo.baseName() + "_optimized.pdf", "PDF Files (*.pdf)");
        
        if (outputPath.isEmpty()) return;
        if (inputInfo.absoluteFilePath() == QFileInfo(outputPath).absoluteFilePath()) {
            QMessageBox::warning(this, "PDF Optimizer", "Output cannot overwrite the original file.");
            return;
        }

        // Determine Preset
        QString presetFlag = "/screen";
        int presetIndex = ui->pdfPresetCombo->currentIndex();
        if (presetIndex == 1) presetFlag = "/ebook";
        else if (presetIndex == 2) presetFlag = "/printer";
        else if (presetIndex == 3) presetFlag = "/prepress";

        // Build GS Arguments
        QStringList args;
        args << "-sDEVICE=pdfwrite" 
             << "-dCompatibilityLevel=1.4" 
             << "-dPDFSETTINGS=" + presetFlag 
             << "-dNOPAUSE" 
             << "-dQUIET" 
             << "-dBATCH" 
             << "-sOutputFile=" + QDir::toNativeSeparators(outputPath) 
             << QDir::toNativeSeparators(inputPath);

        // Lock UI during async operation
        ui->pdfOptimizeButton->setEnabled(false);
        ui->progressBar->setMaximum(0); // Indeterminate progress
        ui->statusLabel->setText("Optimizing PDF with Ghostscript...");

        // Connect completion handler dynamically for this specific run
        QMetaObject::Connection* connection = new QMetaObject::Connection;
        *connection = connect(gsProcess, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), 
            [this, inputPath, outputPath, connection](int exitCode, QProcess::ExitStatus exitStatus) {
                
                ui->pdfOptimizeButton->setEnabled(true);
                ui->progressBar->setMaximum(100);
                ui->progressBar->setValue(100);
                QObject::disconnect(*connection);
                delete connection;

                if (exitStatus == QProcess::CrashExit || exitCode != 0) {
                    ui->statusLabel->setText("Optimization failed.");
                    QMessageBox::critical(this, "Ghostscript Error", 
                        "Failed to process PDF. Ensure Ghostscript is correctly installed and the path is valid.");
                    return;
                }

                qint64 originalSize = QFileInfo(inputPath).size();
                qint64 newSize = QFileInfo(outputPath).size();

                ui->originalSizeLabel->setText("Original: " + formatSize(originalSize));
                ui->compressedSizeLabel->setText("Result: " + formatSize(newSize));

                if (newSize < originalSize) {
                    qint64 saved = originalSize - newSize;
                    double percent = (saved * 100.0) / originalSize;
                    ui->ratioLabel->setText("Saved " + formatSize(saved) + " (" + QString::number(percent, 'f', 1) + "%)");
                    ui->statusLabel->setText("PDF optimization successful.");
                } else {
                    double percentIncrease = ((newSize - originalSize) * 100.0) / originalSize;
                    ui->ratioLabel->setText("Increased by " + formatSize(newSize - originalSize) + " (" + QString::number(percentIncrease, 'f', 1) + "%)");
                    ui->statusLabel->setText("Result is larger than original.");
                    QMessageBox::information(this, "Optimization Result", 
                        "The resulting PDF is larger than the original.\n\nThis happens if the original PDF is already heavily optimized, or if the selected quality preset enforces higher internal standards than the source file.");
                }
            });

        gsProcess->start(gsExe, args);
        
        if (!gsProcess->waitForStarted()) {
            QMessageBox::critical(this, "Execution Error", "Could not start Ghostscript. Verify the executable path.");
            ui->pdfOptimizeButton->setEnabled(true);
            ui->progressBar->setMaximum(100);
            ui->progressBar->setValue(0);
            QObject::disconnect(*connection);
            delete connection;
        }
    });
}

MainWindow::~MainWindow() {
    if (gsProcess->state() == QProcess::Running) {
        gsProcess->kill();
        gsProcess->waitForFinished();
    }
    delete ui;
}