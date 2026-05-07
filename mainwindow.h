#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QMap>

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

class QSqlTableModel;
class QSqlRelationalTableModel;
class QSqlQueryModel;
class QTableView;
class QLineEdit;
class QSpinBox;
class QDoubleSpinBox;
class QComboBox;
class QDateEdit;
class QPushButton;
class QStackedWidget;
class QFrame;
class QPropertyAnimation;
class QLabel;
class QButtonGroup;
class QGraphicsOpacityEffect;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private:
    // ── UI construction ────────────────────────────────────────────────
    void       setupAppUi();
    QString    buildStyleSheet() const;
    QWidget*   buildDashboardPage();
    QWidget*   buildProductsPage();
    QWidget*   buildCategoriesPage();
    QWidget*   buildSuppliersPage();
    QWidget*   buildIncomePage();
    QWidget*   buildExpensePage();
    QWidget*   buildReportsPage();
    QWidget*   buildEmployeesPage();
    QWidget*   buildSchemaPage();
    QWidget*   buildAuditPage();
    QWidget*   buildStatCard(const QString &title, QLabel *&outValue, const QString &color);

    // ── Data operations ────────────────────────────────────────────────
    void refreshAll();
    void refreshReferenceModels();
    void refreshProductCombos();
    void refreshReports();
    void refreshDashboard();
    void refreshIncomeHistory();
    void refreshExpenseHistory();
    void refreshAuditLog();
    bool exportAuditLogCsv();
    bool writeAuditLog(const QString &action, const QString &entity, int entityId,
                       const QString &details, const QString &actor = "admin");
    void showLowStockNotification(int lowStockCount);
    bool runMovementTransaction(bool isIncome);

    // ── Navigation ─────────────────────────────────────────────────────
    void navigateTo(int index);
    void toggleSidebar();

    // ── Layout ─────────────────────────────────────────────────────────
    QFrame             *m_sidebar  = nullptr;
    QStackedWidget     *m_stack    = nullptr;
    QPropertyAnimation *m_sideAnim = nullptr;
    bool                m_sideOpen = true;
    QButtonGroup       *m_navGroup = nullptr;

    // ── Dashboard labels ───────────────────────────────────────────────
    QLabel *m_statProducts  = nullptr;
    QLabel *m_statLowStock  = nullptr;
    QLabel *m_statIncomeDay = nullptr;
    QLabel *m_statExpDay    = nullptr;
    QLabel *m_lowStockToast = nullptr;
    QGraphicsOpacityEffect *m_toastOpacity = nullptr;
    QPropertyAnimation *m_toastFadeAnim = nullptr;
    int m_lastLowStockCount = -1;

    // ── Dashboard models ───────────────────────────────────────────────
    QSqlQueryModel *m_dashMovModel   = nullptr;
    QSqlQueryModel *m_dashAlertModel = nullptr;

    // ── Table models ───────────────────────────────────────────────────
    QSqlTableModel           *m_categoriesModel = nullptr;
    QSqlTableModel           *m_suppliersModel  = nullptr;
    QSqlRelationalTableModel *m_productsModel   = nullptr;
    QSqlTableModel           *m_employeesModel  = nullptr;

    // ── History models ─────────────────────────────────────────────────
    QSqlQueryModel *m_incomeHistModel = nullptr;
    QSqlQueryModel *m_expHistModel    = nullptr;

    // ── Report model ───────────────────────────────────────────────────
    QSqlQueryModel *m_reportModel = nullptr;
    QSqlQueryModel *m_auditModel  = nullptr;

    // ── Combo index maps ───────────────────────────────────────────────
    QMap<int, int> m_incomeProductIdx;
    QMap<int, int> m_expProductIdx;
    QMap<int, int> m_supplierIdx;

    // ── Income form ────────────────────────────────────────────────────
    QComboBox      *m_incomeProduct  = nullptr;
    QComboBox      *m_incomeSupplier = nullptr;
    QSpinBox       *m_incomeQty      = nullptr;
    QDoubleSpinBox *m_incomePrice    = nullptr;
    QLineEdit      *m_incomeNote     = nullptr;

    // ── Expense form ───────────────────────────────────────────────────
    QComboBox *m_expProduct = nullptr;
    QSpinBox  *m_expQty     = nullptr;
    QLineEdit *m_expDest    = nullptr;
    QLineEdit *m_expNote    = nullptr;

    // ── Reports ────────────────────────────────────────────────────────
    QTableView *m_reportView = nullptr;

    // ── Audit log page ─────────────────────────────────────────────────
    QTableView *m_auditView = nullptr;
    QComboBox *m_auditActionFilter = nullptr;
    QComboBox *m_auditEntityFilter = nullptr;
    QLineEdit *m_auditSearchEdit = nullptr;
    QDateEdit *m_auditFromDate = nullptr;
    QDateEdit *m_auditToDate = nullptr;

    Ui::MainWindow *ui;
};

#endif // MAINWINDOW_H
