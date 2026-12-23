/** @file
 * @ingroup tests
 * @brief Анализ APK и передача результата главному окну.
 */
#pragma once

#include <QObject>

/**
 * @brief Анализ APK и передача результата главному окну.
 * @ingroup tests
 *
 * Набор CTest — `apk_analyzer`.
 */
class ApkAnalyzerTest final : public QObject
{
    Q_OBJECT

private slots:
    /** @brief Проверяет сигнал ошибки и пустой результат при недоступном файле. */
    void missingFile();
    /** @brief Сверяет поля демонстрационного APK с манифестом. Без AAPT2 или готового APK сценарий пропускается. */
    void fixtureIfBuilt();
};
